#pragma once
#include "TaskBarDlg.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
class CWin11TaskbarDlg :
    public CTaskBarDlg
{
public:
    CWin11TaskbarDlg();
    ~CWin11TaskbarDlg() override;

private:
    // 通过 CTaskBarDlg 继承
    void InitTaskbarWnd() override;
    virtual void AdjustTaskbarWndPos(bool force_adjust) override;
    void ResetTaskbarPos() override;
    virtual HWND GetParentHwnd() override;
    int GetMaxWindowWidth() override;

    //任务栏窗口是否显示在任务栏按钮和通知区域之间
    bool IsTaskbarWndOnRightSide();
    //通知区域左边缘的水平位置
    int GetNotifyAreaPosX();
    //任务栏窗口右边缘的水平位置，AdjustTaskbarWndPos的定位与GetMaxWindowWidth的宽度上限共用此值
    int GetTaskbarWndRightEdgeX();
    //启动查询任务栏按钮区域的线程（重复调用无效）
    void StartTaskbarButtonsQueryThread();
    //查询线程的主体：每秒通过UI Automation获取一次任务栏按钮区域的右边缘
    void TaskbarButtonsQueryThread();
    bool IsTaskbarButtonsQueryStopped();

    HWND m_hNotify;     //任务栏通知区域的句柄
    HWND m_hStart;      //开始按钮的句柄
    CRect m_rcNotify;   //任务栏通知区域的矩形区域
    CRect m_rcStart;     //开始按钮的矩形区域
    int m_last_notify_width{};
    int m_last_start_pos{};

    std::thread m_taskbar_buttons_query_thread;     //查询任务栏按钮区域的线程
    std::mutex m_taskbar_buttons_query_mutex;
    std::condition_variable m_taskbar_buttons_query_cv;
    bool m_stop_taskbar_buttons_query{};            //通知查询线程退出
    //任务栏按钮区域的右边缘（屏幕坐标），-1表示尚未获取到或获取失败
    std::atomic<int> m_taskbar_buttons_right{ -1 };

    // 通过 CTaskBarDlg 继承
    void CheckTaskbarOnTopOrBottom() override;

};

