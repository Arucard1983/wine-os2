# pmwin.spec - OS/2 Presentation Manager Window Subsystem
# (c) Arucard 2026 - Wine-OS/2 Project

# Private auxiliary functions
@ cdecl os2_pm_get_active_client_hwnd()

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
701  cdecl WinAlarm(long long) os2_WinAlarm
703  cdecl WinBeginPaint(long long ptr) os2_WinBeginPaint
704  cdecl WinCalcFrameRect(long ptr long) os2_WinCalcFrameRect
716  cdecl WinCreateMsgQueue(long long) os2_WinCreateMsgQueue
726  cdecl WinDestroyMsgQueue(long) os2_WinDestroyMsgQueue
727  cdecl WinDestroyPointer(long) os2_WinDestroyPointer
728  cdecl WinDestroyWindow(long) os2_WinDestroyWindow
729  cdecl WinDismissDlg(long long) os2_WinDismissDlg
734  cdecl WinDrawPointer(long long long long long) os2_WinDrawPointer
735  cdecl WinEnableWindow(long long) os2_WinEnableWindow
736  cdecl WinEnableWindowUpdate(long long long) os2_WinEnableWindowUpdate
738  cdecl WinEndPaint(long) os2_WinEndPaint
743  cdecl WinFillRect(long ptr long) os2_WinFillRect
752  cdecl WinGetKeyState(long long) os2_WinGetKeyState
757  cdecl WinGetPS(long) os2_WinGetPS
763  cdecl WinInitialize(long) os2_WinInitialize
765  cdecl WinInvalidateRect(long ptr long) os2_WinInvalidateRect
766  cdecl WinInvalidateRegion(long long long) os2_WinInvalidateRegion
773  cdecl WinIsWindowEnabled(long) os2_WinIsWindowEnabled
775  cdecl WinIsWindowVisible(long) os2_WinIsWindowVisible
776  cdecl WinLoadAccelTable(long long long) os2_WinLoadAccelTable
778  cdecl WinLoadMenu(long long long) os2_WinLoadMenu
779  cdecl WinLoadMessage(long long long long ptr) os2_WinLoadMessage
780  cdecl WinLoadPointer(long long long) os2_WinLoadPointer
781  cdecl WinLoadString(long long long long ptr) os2_WinLoadString
787  cdecl WinMapDlgPoints(long ptr long long) os2_WinMapDlgPoints
788  cdecl WinMapWindowPoints(long long ptr long) os2_WinMapWindowPoints
789  cdecl WinMessageBox(long long ptr ptr long long) os2_WinMessageBox
794  cdecl WinOpenWindowDC(long) os2_WinOpenWindowDC
796  cdecl WinProcessDlg(long) os2_WinProcessDlg
800  cdecl WinQueryAnchorBlock(long) os2_WinQueryAnchorBlock
804  cdecl WinQueryCapture(long) os2_WinQueryCapture
813  cdecl WinQueryDesktopWindow(long) os2_WinQueryDesktopWindow
814  cdecl WinQueryDlgItemShort(long long ptr long) os2_WinQueryDlgItemShort
815  cdecl WinQueryDlgItemText(long long long ptr) os2_WinQueryDlgItemText
823  cdecl WinQueryPointerPos(long ptr) os2_WinQueryPointerPos
828  cdecl WinQuerySysPointer(long long long) os2_WinQuerySysPointer
829  cdecl WinQuerySysValue(long long) os2_WinQuerySysValue
834  cdecl WinQueryWindow(long long) os2_WinQueryWindow
835  cdecl WinQueryWindowDC(long) os2_WinQueryWindowDC
837  cdecl WinQueryWindowPos(long ptr) os2_WinQueryWindowPos
838  cdecl WinQueryWindowProcess(long ptr ptr) os2_WinQueryWindowProcess
839  cdecl WinQueryWindowPtr(long long) os2_WinQueryWindowPtr
840  cdecl WinQueryWindowRect(long ptr) os2_WinQueryWindowRect
841  cdecl WinQueryWindowText(long long ptr) os2_WinQueryWindowText
843  cdecl WinQueryWindowULong(long long) os2_WinQueryWindowULong
844  cdecl WinQueryWindowUShort(long long) os2_WinQueryWindowUShort
848  cdecl WinReleasePS(long) os2_WinReleasePS
850  cdecl WinSetAccelTable(long long long) os2_WinSetAccelTable
851  cdecl WinSetActiveWindow(long long) os2_WinSetActiveWindow
853  cdecl WinSetCapture(long long) os2_WinSetCapture
857  cdecl WinSetCp(long long) os2_WinSetCp
858  cdecl WinSetDlgItemShort(long long long long) os2_WinSetDlgItemShort
859  cdecl WinSetDlgItemText(long long ptr) os2_WinSetDlgItemText
860  cdecl WinSetFocus(long long) os2_WinSetFocus
866  cdecl WinSetPointer(long long) os2_WinSetPointer
867  cdecl WinSetPointerPos(long long long) os2_WinSetPointerPos
875  cdecl WinSetWindowPos(long long long long long long long) os2_WinSetWindowPos
876  cdecl WinSetWindowPtr(long long ptr) os2_WinSetWindowPtr
877  cdecl WinSetWindowText(long ptr) os2_WinSetWindowText
878  cdecl WinSetWindowULong(long long long) os2_WinSetWindowULong
879  cdecl WinSetWindowUShort(long long long) os2_WinSetWindowUShort
880  cdecl WinShowCursor(long long) os2_WinShowCursor
881  cdecl WinShowPointer(long long) os2_WinShowPointer
883  cdecl WinShowWindow(long long) os2_WinShowWindow
884  cdecl WinStartTimer(long long long long) os2_WinStartTimer
885  cdecl WinStopTimer(long long long) os2_WinStopTimer
888  cdecl WinTerminate(long) os2_WinTerminate
899  cdecl WinWindowFromID(long long) os2_WinWindowFromID
903  cdecl WinSendDlgItemMsg(long long long long long) os2_WinSendDlgItemMsg
908  cdecl WinCreateStdWindow(long long ptr ptr ptr long long long ptr) os2_WinCreateStdWindow
909  cdecl WinCreateWindow(long ptr ptr long long long long long long long long ptr ptr) os2_WinCreateWindow
910  cdecl WinDefDlgProc(long long long long) os2_WinDefDlgProc
911  cdecl WinDefWindowProc(long long long long) os2_WinDefWindowProc
912  cdecl WinDispatchMsg(long ptr) os2_WinDispatchMsg
913  cdecl WinDrawText(long long ptr ptr long long long) os2_WinDrawText
915  cdecl WinGetMsg(long ptr long long long) os2_WinGetMsg
919  cdecl WinPostMsg(long long long long) os2_WinPostMsg
920  cdecl WinSendMsg(long long long long) os2_WinSendMsg
922  cdecl WinCreateDlg(long long ptr ptr ptr) os2_WinCreateDlg
923  cdecl WinDlgBox(long long ptr long long ptr) os2_WinDlgBox
924  cdecl WinLoadDlg(long long ptr long long ptr) os2_WinLoadDlg
926  cdecl WinRegisterClass(long ptr ptr long long) os2_WinRegisterClass
929  cdecl WinSubclassWindow(long ptr) os2_WinSubclassWindow
938  cdecl WinSetPresParam(long long long ptr) os2_WinSetPresParam
939  cdecl WinQueryPresParam(long long long ptr long ptr long) os2_WinQueryPresParam
1000 cdecl WinQueryVisibleRegion(long long) os2_WinQueryVisibleRegion
1001 cdecl WinSetVisibleRegionNotify(long long) os2_WinSetVisibleRegionNotify

# =========================================================================
# NE 16-BIT Thunks (Offset 10000)
# =========================================================================
10001 cdecl Win16QueryDesktopWindow(ptr) os2_Win16QueryDesktopWindow
10003 cdecl Win16RegisterClass(ptr) os2_Win16RegisterClass
10006 cdecl Win16CreateWindow(ptr) os2_Win16CreateWindow
10007 cdecl Win16DestroyWindow(ptr) os2_Win16DestroyWindow
10008 cdecl Win16SetWindowPos(ptr) os2_Win16SetWindowPos
10010 cdecl Win16QueryWindowPos(ptr) os2_Win16QueryWindowPos
10011 cdecl Win16EnableWindow(ptr) os2_Win16EnableWindow
10012 cdecl Win16IsWindowEnabled(ptr) os2_Win16IsWindowEnabled
10013 cdecl Win16ShowWindow(ptr) os2_Win16ShowWindow
10014 cdecl Win16EnableWindowUpdate(ptr) os2_Win16EnableWindowUpdate
10015 cdecl Win16IsWindowVisible(ptr) os2_Win16IsWindowVisible
10016 cdecl Win16SetWindowText(ptr) os2_Win16SetWindowText
10017 cdecl Win16QueryWindowText(ptr) os2_Win16QueryWindowText
10019 cdecl Win16WindowFromID(ptr) os2_Win16WindowFromID
10025 cdecl Win16QueryWindow(ptr) os2_Win16QueryWindow
10026 cdecl Win16QueryWindowRect(ptr) os2_Win16QueryWindowRect
10027 cdecl Win16QueryWindowProcess(ptr) os2_Win16QueryWindowProcess
10028 cdecl Win16SetWindowUShort(ptr) os2_Win16SetWindowUShort
10029 cdecl Win16QueryWindowUShort(ptr) os2_Win16QueryWindowUShort
10030 cdecl Win16SetWindowULong(ptr) os2_Win16SetWindowULong
10031 cdecl Win16QueryWindowULong(ptr) os2_Win16QueryWindowULong
10036 cdecl Win16MapWindowPoints(ptr) os2_Win16MapWindowPoints
10037 cdecl Win16SubclassWindow(ptr) os2_Win16SubclassWindow
10041 cdecl Win16OpenWindowDC(ptr) os2_Win16OpenWindowDC
10043 cdecl Win16GetPS(ptr) os2_Win16GetPS
10044 cdecl Win16ReleasePS(ptr) os2_Win16ReleasePS
10045 cdecl Win16BeginPaint(ptr) os2_Win16BeginPaint
10046 cdecl Win16EndPaint(ptr) os2_Win16EndPaint
10047 cdecl Win16InvalidateRect(ptr) os2_Win16InvalidateRect
10048 cdecl Win16InvalidateRegion(ptr) os2_Win16InvalidateRegion
10058 cdecl Win16CreateMsgQueue(ptr) os2_Win16CreateMsgQueue
10059 cdecl Win16DestroyMsgQueue(ptr) os2_Win16DestroyMsgQueue
10061 cdecl Win16SendMsg(ptr) os2_Win16SendMsg
10065 cdecl Win16GetMsg(ptr) os2_Win16GetMsg
10068 cdecl Win16DispatchMsg(ptr) os2_Win16DispatchMsg
10069 cdecl Win16PostMsg(ptr) os2_Win16PostMsg
10075 cdecl Win16SetCapture(ptr) os2_Win16SetCapture
10076 cdecl Win16QueryCapture(ptr) os2_Win16QueryCapture
10077 cdecl Win16SetFocus(ptr) os2_Win16SetFocus
10079 cdecl Win16SetActiveWindow(ptr) os2_Win16SetActiveWindow
10084 cdecl Win16StartTimer(ptr) os2_Win16StartTimer
10085 cdecl Win16StopTimer(ptr) os2_Win16StopTimer
10087 cdecl Win16LoadPointer(ptr) os2_Win16LoadPointer
10089 cdecl Win16DestroyPointer(ptr) os2_Win16DestroyPointer
10091 cdecl Win16QuerySysPointer(ptr) os2_Win16QuerySysPointer
10092 cdecl Win16SetPointer(ptr) os2_Win16SetPointer
10094 cdecl Win16ShowPointer(ptr) os2_Win16ShowPointer
10095 cdecl Win16SetPointerPos(ptr) os2_Win16SetPointerPos
10096 cdecl Win16QueryPointerPos(ptr) os2_Win16QueryPointerPos
10100 cdecl Win16ShowCursor(ptr) os2_Win16ShowCursor
10102 cdecl Win16LoadAccelTable(ptr) os2_Win16LoadAccelTable
10106 cdecl Win16SetAccelTable(ptr) os2_Win16SetAccelTable
10122 cdecl Win16LoadDlg(ptr) os2_Win16LoadDlg
10123 cdecl Win16CreateDlg(ptr) os2_Win16CreateDlg
10124 cdecl Win16ProcessDlg(ptr) os2_Win16ProcessDlg
10125 cdecl Win16DlgBox(ptr) os2_Win16DlgBox
10126 cdecl Win16DismissDlg(ptr) os2_Win16DismissDlg
10127 cdecl Win16SendDlgItemMsg(ptr) os2_Win16SendDlgItemMsg
10128 cdecl Win16SetDlgItemShort(ptr) os2_Win16SetDlgItemShort
10129 cdecl Win16QueryDlgItemShort(ptr) os2_Win16QueryDlgItemShort
10130 cdecl Win16MapDlgPoints(ptr) os2_Win16MapDlgPoints
10134 cdecl Win16SetDlgItemText(ptr) os2_Win16SetDlgItemText
10135 cdecl Win16QueryDlgItemText(ptr) os2_Win16QueryDlgItemText
10136 cdecl Win16LoadMenu(ptr) os2_Win16LoadMenu
10138 cdecl Win16Alarm(ptr) os2_Win16Alarm
10139 cdecl Win16MessageBox(ptr) os2_Win16MessageBox
10140 cdecl Win16CreateStdWindow(ptr) os2_Win16CreateStdWindow
10143 cdecl Win16CalcFrameRect(ptr) os2_Win16CalcFrameRect
10149 cdecl Win16QuerySysValue(ptr) os2_Win16QuerySysValue
10157 cdecl Win16LoadString(ptr) os2_Win16LoadString
10158 cdecl Win16LoadMessage(ptr) os2_Win16LoadMessage
10173 cdecl Win16FillRect(ptr) os2_Win16FillRect
10177 cdecl Win16DrawPointer(ptr) os2_Win16DrawPointer
10178 cdecl Win16DefWindowProc(ptr) os2_Win16DefWindowProc
10179 cdecl Win16DefDlgProc(ptr) os2_Win16DefDlgProc
10211 cdecl Win16GetKeyState(ptr) os2_Win16GetKeyState
10215 cdecl Win16SetCp(ptr) os2_Win16SetCp
10246 cdecl Win16Initialize(ptr) os2_Win16Initialize
10247 cdecl Win16Terminate(ptr) os2_Win16Terminate
10265 cdecl Win16QueryWindowDC(ptr) os2_Win16QueryWindowDC
10267 cdecl Win16DrawText(ptr) os2_Win16DrawText
10269 cdecl Win16QueryWindowPtr(ptr) os2_Win16QueryWindowPtr
10270 cdecl Win16SetWindowPtr(ptr) os2_Win16SetWindowPtr
10301 cdecl Win16SetPresParam(ptr) os2_Win16SetPresParam
10302 cdecl Win16QueryPresParam(ptr) os2_Win16QueryPresParam
10609 cdecl Win16QueryAnchorBlock(ptr) os2_Win16QueryAnchorBlock

# =========================================================================
# LX 32-BIT Thunks (Offset 20000)
# =========================================================================
20701 cdecl Win32Alarm(ptr) os2_Win32Alarm
20703 cdecl Win32BeginPaint(ptr) os2_Win32BeginPaint
20704 cdecl Win32CalcFrameRect(ptr) os2_Win32CalcFrameRect
20716 cdecl Win32CreateMsgQueue(ptr) os2_Win32CreateMsgQueue
20726 cdecl Win32DestroyMsgQueue(ptr) os2_Win32DestroyMsgQueue
20727 cdecl Win32DestroyPointer(ptr) os2_Win32DestroyPointer
20728 cdecl Win32DestroyWindow(ptr) os2_Win32DestroyWindow
20729 cdecl Win32DismissDlg(ptr) os2_Win32DismissDlg
20734 cdecl Win32DrawPointer(ptr) os2_Win32DrawPointer
20735 cdecl Win32EnableWindow(ptr) os2_Win32EnableWindow
20736 cdecl Win32EnableWindowUpdate(ptr) os2_Win32EnableWindowUpdate
20738 cdecl Win32EndPaint(ptr) os2_Win32EndPaint
20743 cdecl Win32FillRect(ptr) os2_Win32FillRect
20752 cdecl Win32GetKeyState(ptr) os2_Win32GetKeyState
20757 cdecl Win32GetPS(ptr) os2_Win32GetPS
20763 cdecl Win32Initialize(ptr) os2_Win32Initialize
20765 cdecl Win32InvalidateRect(ptr) os2_Win32InvalidateRect
20766 cdecl Win32InvalidateRegion(ptr) os2_Win32InvalidateRegion
20773 cdecl Win32IsWindowEnabled(ptr) os2_Win32IsWindowEnabled
20775 cdecl Win32IsWindowVisible(ptr) os2_Win32IsWindowVisible
20776 cdecl Win32LoadAccelTable(ptr) os2_Win32LoadAccelTable
20778 cdecl Win32LoadMenu(ptr) os2_Win32LoadMenu
20779 cdecl Win32LoadMessage(ptr) os2_Win32LoadMessage
20780 cdecl Win32LoadPointer(ptr) os2_Win32LoadPointer
20781 cdecl Win32LoadString(ptr) os2_Win32LoadString
20787 cdecl Win32MapDlgPoints(ptr) os2_Win32MapDlgPoints
20788 cdecl Win32MapWindowPoints(ptr) os2_Win32MapWindowPoints
20789 cdecl Win32MessageBox(ptr) os2_Win32MessageBox
20794 cdecl Win32OpenWindowDC(ptr) os2_Win32OpenWindowDC
20796 cdecl Win32ProcessDlg(ptr) os2_Win32ProcessDlg
20800 cdecl Win32QueryAnchorBlock(ptr) os2_Win32QueryAnchorBlock
20804 cdecl Win32QueryCapture(ptr) os2_Win32QueryCapture
20813 cdecl Win32QueryDesktopWindow(ptr) os2_Win32QueryDesktopWindow
20814 cdecl Win32QueryDlgItemShort(ptr) os2_Win32QueryDlgItemShort
20815 cdecl Win32QueryDlgItemText(ptr) os2_Win32QueryDlgItemText
20823 cdecl Win32QueryPointerPos(ptr) os2_Win32QueryPointerPos
20828 cdecl Win32QuerySysPointer(ptr) os2_Win32QuerySysPointer
20829 cdecl Win32QuerySysValue(ptr) os2_Win32QuerySysValue
20834 cdecl Win32QueryWindow(ptr) os2_Win32QueryWindow
20835 cdecl Win32QueryWindowDC(ptr) os2_Win32QueryWindowDC
20837 cdecl Win32QueryWindowPos(ptr) os2_Win32QueryWindowPos
20838 cdecl Win32QueryWindowProcess(ptr) os2_Win32QueryWindowProcess
20839 cdecl Win32QueryWindowPtr(ptr) os2_Win32QueryWindowPtr
20840 cdecl Win32QueryWindowRect(ptr) os2_Win32QueryWindowRect
20841 cdecl Win32QueryWindowText(ptr) os2_Win32QueryWindowText
20843 cdecl Win32QueryWindowULong(ptr) os2_Win32QueryWindowULong
20844 cdecl Win32QueryWindowUShort(ptr) os2_Win32QueryWindowUShort
20848 cdecl Win32ReleasePS(ptr) os2_Win32ReleasePS
20850 cdecl Win32SetAccelTable(ptr) os2_Win32SetAccelTable
20851 cdecl Win32SetActiveWindow(ptr) os2_Win32SetActiveWindow
20853 cdecl Win32SetCapture(ptr) os2_Win32SetCapture
20857 cdecl Win32SetCp(ptr) os2_Win32SetCp
20858 cdecl Win32SetDlgItemShort(ptr) os2_Win32SetDlgItemShort
20859 cdecl Win32SetDlgItemText(ptr) os2_Win32SetDlgItemText
20860 cdecl Win32SetFocus(ptr) os2_Win32SetFocus
20866 cdecl Win32SetPointer(ptr) os2_Win32SetPointer
20867 cdecl Win32SetPointerPos(ptr) os2_Win32SetPointerPos
20875 cdecl Win32SetWindowPos(ptr) os2_Win32SetWindowPos
20876 cdecl Win32SetWindowPtr(ptr) os2_Win32SetWindowPtr
20877 cdecl Win32SetWindowText(ptr) os2_Win32SetWindowText
20878 cdecl Win32SetWindowULong(ptr) os2_Win32SetWindowULong
20879 cdecl Win32SetWindowUShort(ptr) os2_Win32SetWindowUShort
20880 cdecl Win32ShowCursor(ptr) os2_Win32ShowCursor
20881 cdecl Win32ShowPointer(ptr) os2_Win32ShowPointer
20883 cdecl Win32ShowWindow(ptr) os2_Win32ShowWindow
20884 cdecl Win32StartTimer(ptr) os2_Win32StartTimer
20885 cdecl Win32StopTimer(ptr) os2_Win32StopTimer
20888 cdecl Win32Terminate(ptr) os2_Win32Terminate
20899 cdecl Win32WindowFromID(ptr) os2_Win32WindowFromID
20903 cdecl Win32SendDlgItemMsg(ptr) os2_Win32SendDlgItemMsg
20908 cdecl Win32CreateStdWindow(ptr) os2_Win32CreateStdWindow
20909 cdecl Win32CreateWindow(ptr) os2_Win32CreateWindow
20910 cdecl Win32DefDlgProc(ptr) os2_Win32DefDlgProc
20911 cdecl Win32DefWindowProc(ptr) os2_Win32DefWindowProc
20912 cdecl Win32DispatchMsg(ptr) os2_Win32DispatchMsg
20913 cdecl Win32DrawText(ptr) os2_Win32DrawText
20915 cdecl Win32GetMsg(ptr) os2_Win32GetMsg
20919 cdecl Win32PostMsg(ptr) os2_Win32PostMsg
20920 cdecl Win32SendMsg(ptr) os2_Win32SendMsg
20922 cdecl Win32CreateDlg(ptr) os2_Win32CreateDlg
20923 cdecl Win32DlgBox(ptr) os2_Win32DlgBox
20924 cdecl Win32LoadDlg(ptr) os2_Win32LoadDlg
20926 cdecl Win32RegisterClass(ptr) os2_Win32RegisterClass
20929 cdecl Win32SubclassWindow(ptr) os2_Win32SubclassWindow
20938 cdecl Win32SetPresParam(ptr) os2_Win32SetPresParam
20939 cdecl Win32QueryPresParam(ptr) os2_Win32QueryPresParam
21000 cdecl Win32QueryVisibleRegion(ptr) os2_Win32QueryVisibleRegion
21001 cdecl Win32SetVisibleRegionNotify(ptr) os2_Win32SetVisibleRegionNotify