# Agent Note: Win11 任務欄空間不足時自動裁減任務欄視窗的顯示項目

Status: implemented

## Problem

Windows 11 的任務欄視窗（嵌在工作列上顯示網速、CPU、記憶體等資訊的小窗）固定放在任務欄按鈕區與通知區之間，位置只按通知區左緣推算（`Win11TaskbarDlg.cpp` 的 `AdjustTaskbarWndPos`），不知道按鈕區佔了多寬。任務欄按鈕一多，視窗就壓在按鈕上：按鈕圖示透過透明背景顯現，按鈕本身無法點擊。上游 issue #1158、#1702、#1787、#1981、#2113 均為此問題，至今未修。

Win11 的任務欄按鈕由 XAML 渲染，`MSTaskSwWClass`／`ReBarWindow32` 的矩形（實測 x=55～407）遠小於真實按鈕區（實測 x=99～847），不能用作避讓依據；上游亦因此停用了「貼近圖標」選項（`TaskBarDlg.cpp` 的 `IsTaskbarCloseToIconEnable`）。

## Decision

任務欄視窗的寬度不得超過「按鈕區右緣到通知區左緣」的可用寬度；放不下時，按「項目順序」由尾至頭裁掉顯示項目，直到放得下為止；可用寬度恢復時自動還原。

- **量測**：`CWin11TaskbarDlg::GetMaxWindowWidth()` 以 UI Automation 讀取每個 `Taskbar.TaskListButtonAutomationPeer` 的右緣並取最右者；可用寬度 = 任務欄視窗右緣 − 按鈕右緣 − 2（右緣 = 通知區左緣 + 2，顯示小組件且任務欄靠左時再減 `taskbar_left_space_win11`）。右緣的計算與 `AdjustTaskbarWndPos` 共用 `GetTaskbarWndRightEdgeX()`，確保「寬度上限」與「實際定位」使用同一條右緣。
- **查詢路徑**：`Shell_TrayWnd` → `Windows.UI.Input.InputSite.WindowClass` → `Taskbar.TaskbarFrameAutomationPeer` → 子元素 `Taskbar.TaskListButtonAutomationPeer`（以 `FindAllBuildCache` 快取 `BoundingRectangle`）；找不到 TaskbarFrame 時退回整棵子樹搜尋。單次查詢實測約 10～40ms。
- **查詢線程**：UIA 查詢在 `CWin11TaskbarDlg` 自建的工作線程上每秒執行一次，結果以 `std::atomic<int>` 交給 UI 線程；該線程自行 `CoInitializeEx(COINIT_MULTITHREADED)`，因為主程序的 UI 線程從未初始化 COM（項目內無 `AfxOleInit`／`CoInitialize`）。連接逾時 500ms、交易逾時 1000ms：Explorer 無響應時線程最多阻塞約 1.5 秒，不影響 UI；析構時經條件變量即時喚醒並 join。查詢失敗時保留上一次的結果，避免視窗因瞬時失敗而閃回全寬。
- **裁減**：`CTaskBarDlg::CalculateWindowSize()` 先按全部項目排版，並記錄「只保留前 k 項」時的寬度（`LayoutItems` 在水平排列與兩行配對排列的迴圈內記錄），再取能放進可用寬度的最大 k；裁掉尾部項目後重新排版一次，使矩形區域與 `is_double_line` 標記與裁剪後的列表一致，並移除被裁項目的點擊矩形。
- **防抖**：還原被裁項目時要求再多留 `TASKBAR_AUTO_TRIM_RESTORE_MARGIN`（DPI 6px）餘量，避免數值寬度隨流量抖動而令項目閃進閃出。
- **生效範圍**：只在 Win11 且視窗位於按鈕區與通知區之間時限制寬度；Win10 經典任務欄、Win11 置中對齊且視窗放在開始按鈕左側、懸浮視窗一律不限制。UIA 查不到任何按鈕時不裁剪，維持原行為。
- **最後防線**：縮到只剩 1 項仍放不下時維持重疊，不隱藏——使用者要的是「縮減」而非「看不見」。
- **被裁項目的數值**仍出現在鼠標提示：`GetMouseTipsInfo` 以設定中的顯示項目為準，與版面無關。

## Alternatives considered

- **空間不足時隱藏任務欄視窗**：實作最簡單（同一套 UIA 量測，結果改為 `ShowWindow(SW_HIDE)`），但在按鈕密集的任務欄上會長期看不到任何資訊；使用者明確選擇「自動縮減顯示內容」。
- **以 `MSTaskSwWClass`／`ReBarWindow32` 矩形推算按鈕區**：不需要 UIA，但 Win11 下該矩形與真實按鈕區無關（見 Problem），推算結果必然錯誤。
- **背景改為不透明**：只能消除圖示透出的視覺混亂，按鈕仍被遮擋、無法點擊，問題本質未變。
- **UIA 查詢放在 UI 線程**：程式碼最少，但 UI 線程未初始化 COM，要先在 UI 線程 `CoInitializeEx`，改變主線程的 COM 模式；且 Explorer 卡頓時會拖慢 UI 線程。改用工作線程後兩個問題一併消除，代價只是多約 40 行線程生命週期代碼。
- **固定優先級（顯卡 → 記憶體 → CPU → 網速）而非按「項目順序」裁減**：「項目順序」本身就是使用者排列的優先級，固定優先級要多維護一張與設定脫節的表；兩者在常見配置下結果相同。

## Consequences

- **收益**：任務欄按鈕再多，任務欄視窗也不會壓住按鈕；空間恢復時自動補回項目，無需手動調整設定。
- **代價**：新增對系統組件 `uiautomationcore.lib` 的依賴，以及一條常駐工作線程（每秒一次跨進程 UIA 查詢）；被裁項目在任務欄上暫時看不到，只能靠鼠標提示。
- **驗證**：本機（Win11 26200、任務欄左對齊）以 CI 產物部署後實測：16 個任務欄按鈕時按鈕右緣 803、通知區左緣 934，任務欄視窗寬 131px、位於 x=805～936（可用上限 936 − 803 − 2 = 131），保留上傳／下載／CPU 三項，記憶體與顯卡被裁減且不再覆蓋按鈕；`error.log` 無新異常。還原路徑未手動驗證（需關閉任務欄按鈕騰出空間）。
