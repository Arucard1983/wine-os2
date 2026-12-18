# pmwin.spec - OS/2 Presentation Manager Window Subsystem
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
703 cdecl WinBeginPaint(long long ptr) os2_WinBeginPaint
704 cdecl WinCalcFrameRect(long ptr long) os2_WinCalcFrameRect
716 cdecl WinCreateMsgQueue(long long) os2_WinCreateMsgQueue
726 cdecl WinDestroyMsgQueue(long) os2_WinDestroyMsgQueue
728 cdecl WinDestroyWindow(long) os2_WinDestroyWindow
729 cdecl WinDismissDlg(long long) os2_WinDismissDlg
738 cdecl WinEndPaint(long) os2_WinEndPaint
763 cdecl WinInitialize(long) os2_WinInitialize
773 cdecl WinIsWindowEnabled(long) os2_WinIsWindowEnabled
775 cdecl WinIsWindowVisible(long) os2_WinIsWindowVisible
776 cdecl WinLoadAccelTable(long long long) os2_WinLoadAccelTable
789 cdecl WinMessageBox(long long ptr ptr long long) os2_WinMessageBox
800 cdecl WinQueryAnchorBlock(long) os2_WinQueryAnchorBlock
829 cdecl WinQuerySysValue(long long) os2_WinQuerySysValue
834 cdecl WinQueryWindow(long long) os2_WinQueryWindow
837 cdecl WinQueryWindowPos(long ptr) os2_WinQueryWindowPos
840 cdecl WinQueryWindowRect(long ptr) os2_WinQueryWindowRect
843 cdecl WinQueryWindowULong(long long) os2_WinQueryWindowULong
844 cdecl WinQueryWindowUShort(long long) os2_WinQueryWindowUShort
926 cdecl WinRegisterClass(long ptr ptr long long) os2_WinRegisterClass
850 cdecl WinSetAccelTable(long long long) os2_WinSetAccelTable
857 cdecl WinSetCp(long long) os2_WinSetCp
860 cdecl WinSetFocus(long long) os2_WinSetFocus
875 cdecl WinSetWindowPos(long long long long long long long) os2_WinSetWindowPos
877 cdecl WinSetWindowText(long ptr) os2_WinSetWindowText
878 cdecl WinSetWindowULong(long long long) os2_WinSetWindowULong
879 cdecl WinSetWindowUShort(long long long) os2_WinSetWindowUShort
883 cdecl WinShowWindow(long long) os2_WinShowWindow
888 cdecl WinTerminate(long) os2_WinTerminate
899 cdecl WinWindowFromID(long long) os2_WinWindowFromID
903 cdecl WinSendDlgItemMsg(long long long long long) os2_WinSendDlgItemMsg
908 cdecl WinCreateStdWindow(long long ptr ptr ptr long long long ptr) os2_WinCreateStdWindow
910 cdecl WinDefDlgProc(long long long long) os2_WinDefDlgProc
911 cdecl WinDefWindowProc(long long long long) os2_WinDefWindowProc
912 cdecl WinDispatchMsg(long ptr) os2_WinDispatchMsg
915 cdecl WinGetMsg(long ptr long long long) os2_WinGetMsg
919 cdecl WinPostMsg(long long long long) os2_WinPostMsg
920 cdecl WinSendMsg(long long long long) os2_WinSendMsg
923 cdecl WinDlgBox(long long ptr long long ptr) os2_WinDlgBox
924 cdecl WinLoadDlg(long long ptr long long ptr) os2_WinLoadDlg
929 cdecl WinSubclassWindow(long ptr) os2_WinSubclassWindow
938 cdecl WinSetPresParam(long long long ptr) os2_WinSetPresParam
939 cdecl WinQueryPresParam(long long long ptr long ptr long) os2_WinQueryPresParam
727 cdecl WinDestroyPointer(long) os2_WinDestroyPointer
734 cdecl WinDrawPointer(long long long long long) os2_WinDrawPointer
743 cdecl WinFillRect(long ptr long) os2_WinFillRect
765 cdecl WinInvalidateRect(long ptr long) os2_WinInvalidateRect
780 cdecl WinLoadPointer(long long long) os2_WinLoadPointer
838 cdecl WinQueryWindowProcess(long ptr ptr) os2_WinQueryWindowProcess
853 cdecl WinSetCapture(long long) os2_WinSetCapture
866 cdecl WinSetPointer(long long) os2_WinSetPointer
885 cdecl WinStartTimer(long long long long) os2_WinStartTimer
886 cdecl WinStopTimer(long long long) os2_WinStopTimer
823 cdecl WinQueryPointerPos(long ptr) os2_WinQueryPointerPos
867 cdecl WinSetPointerPos(long long long) os2_WinSetPointerPos
781 cdecl WinLoadString(long long long long ptr) os2_WinLoadString

# =========================================================================
# NE 16-BIT Thunks (Offset 10000)
# =========================================================================
10246 cdecl Win16Initialize(ptr) os2_Win16Initialize
10247 cdecl Win16Terminate(ptr) os2_Win16Terminate
10058 cdecl Win16CreateMsgQueue(ptr) os2_Win16CreateMsgQueue
10059 cdecl Win16DestroyMsgQueue(ptr) os2_Win16DestroyMsgQueue
10003 cdecl Win16RegisterClass(ptr) os2_Win16RegisterClass
10045 cdecl Win16BeginPaint(ptr) os2_Win16BeginPaint
10046 cdecl Win16EndPaint(ptr) os2_Win16EndPaint
10140 cdecl Win16CreateStdWindow(ptr) os2_Win16CreateStdWindow
10007 cdecl Win16DestroyWindow(ptr) os2_Win16DestroyWindow
10013 cdecl Win16ShowWindow(ptr) os2_Win16ShowWindow
10008 cdecl Win16SetWindowPos(ptr) os2_Win16SetWindowPos
10010 cdecl Win16QueryWindowPos(ptr) os2_Win16QueryWindowPos
10143 cdecl Win16CalcFrameRect(ptr) os2_Win16CalcFrameRect
10026 cdecl Win16QueryWindowRect(ptr) os2_Win16QueryWindowRect
10019 cdecl Win16WindowFromID(ptr) os2_Win16WindowFromID
10025 cdecl Win16QueryWindow(ptr) os2_Win16QueryWindow
10016 cdecl Win16SetWindowText(ptr) os2_Win16SetWindowText
10015 cdecl Win16IsWindowVisible(ptr) os2_Win16IsWindowVisible
10012 cdecl Win16IsWindowEnabled(ptr) os2_Win16IsWindowEnabled
10029 cdecl Win16QueryWindowUShort(ptr) os2_Win16QueryWindowUShort
10028 cdecl Win16SetWindowUShort(ptr) os2_Win16SetWindowUShort
10031 cdecl Win16QueryWindowULong(ptr) os2_Win16QueryWindowULong
10030 cdecl Win16SetWindowULong(ptr) os2_Win16SetWindowULong
10069 cdecl Win16PostMsg(ptr) os2_Win16PostMsg
10061 cdecl Win16SendMsg(ptr) os2_Win16SendMsg
10065 cdecl Win16GetMsg(ptr) os2_Win16GetMsg
10068 cdecl Win16DispatchMsg(ptr) os2_Win16DispatchMsg
10178 cdecl Win16DefWindowProc(ptr) os2_Win16DefWindowProc
10077 cdecl Win16SetFocus(ptr) os2_Win16SetFocus
10149 cdecl Win16QuerySysValue(ptr) os2_Win16QuerySysValue
10179 cdecl Win16DefDlgProc(ptr) os2_Win16DefDlgProc
10126 cdecl Win16DismissDlg(ptr) os2_Win16DismissDlg
10127 cdecl Win16SendDlgItemMsg(ptr) os2_Win16SendDlgItemMsg
10102 cdecl Win16LoadAccelTable(ptr) os2_Win16LoadAccelTable
10106 cdecl Win16SetAccelTable(ptr) os2_Win16SetAccelTable
10139 cdecl Win16MessageBox(ptr) os2_Win16MessageBox
10609 cdecl Win16QueryAnchorBlock(ptr) os2_Win16QueryAnchorBlock
10215 cdecl Win16SetCp(ptr) os2_Win16SetCp
10301 cdecl Win16SetPresParam(ptr) os2_Win16SetPresParam
10302 cdecl Win16QueryPresParam(ptr) os2_Win16QueryPresParam
10027 cdecl Win16QueryWindowProcess(ptr) os2_Win16QueryWindowProcess
10047 cdecl Win16InvalidateRect(ptr) os2_Win16InvalidateRect
10075 cdecl Win16SetCapture(ptr) os2_Win16SetCapture
10084 cdecl Win16StartTimer(ptr) os2_Win16StartTimer
10085 cdecl Win16StopTimer(ptr) os2_Win16StopTimer
10087 cdecl Win16LoadPointer(ptr) os2_Win16LoadPointer
10089 cdecl Win16DestroyPointer(ptr) os2_Win16DestroyPointer
10092 cdecl Win16SetPointer(ptr) os2_Win16SetPointer
10125 cdecl Win16DlgBox(ptr) os2_Win16DlgBox
10173 cdecl Win16FillRect(ptr) os2_Win16FillRect
10177 cdecl Win16DrawPointer(ptr) os2_Win16DrawPointer
10095 cdecl Win16SetPointerPos(ptr) os2_Win16SetPointerPos
10096 cdecl Win16QueryPointerPos(ptr) os2_Win16QueryPointerPos

# =========================================================================
# LX 32-BIT Thunks (Offset 20000)
# =========================================================================
20703 cdecl Win32BeginPaint(ptr) os2_Win32BeginPaint
20704 cdecl Win32CalcFrameRect(ptr) os2_Win32CalcFrameRect
20716 cdecl Win32CreateMsgQueue(ptr) os2_Win32CreateMsgQueue
20726 cdecl Win32DestroyMsgQueue(ptr) os2_Win32DestroyMsgQueue
20728 cdecl Win32DestroyWindow(ptr) os2_Win32DestroyWindow
20729 cdecl Win32DismissDlg(ptr) os2_Win32DismissDlg
20738 cdecl Win32EndPaint(ptr) os2_Win32EndPaint
20763 cdecl Win32Initialize(ptr) os2_Win32Initialize
20773 cdecl Win32IsWindowEnabled(ptr) os2_Win32IsWindowEnabled
20775 cdecl Win32IsWindowVisible(ptr) os2_Win32IsWindowVisible
20776 cdecl Win32LoadAccelTable(ptr) os2_Win32LoadAccelTable
20789 cdecl Win32MessageBox(ptr) os2_Win32MessageBox
20800 cdecl Win32QueryAnchorBlock(ptr) os2_Win32QueryAnchorBlock
20829 cdecl Win32QuerySysValue(ptr) os2_Win32QuerySysValue
20834 cdecl Win32QueryWindow(ptr) os2_Win32QueryWindow
20837 cdecl Win32QueryWindowPos(ptr) os2_Win32QueryWindowPos
20840 cdecl Win32QueryWindowRect(ptr) os2_Win32QueryWindowRect
20843 cdecl Win32QueryWindowULong(ptr) os2_Win32QueryWindowULong
20844 cdecl Win32QueryWindowUShort(ptr) os2_Win32QueryWindowUShort
20847 cdecl Win32RegisterClass(ptr) os2_Win32RegisterClass
20850 cdecl Win32SetAccelTable(ptr) os2_Win32SetAccelTable
20857 cdecl Win32SetCp(ptr) os2_Win32SetCp
20860 cdecl Win32SetFocus(ptr) os2_Win32SetFocus
20875 cdecl Win32SetWindowPos(ptr) os2_Win32SetWindowPos
20877 cdecl Win32SetWindowText(ptr) os2_Win32SetWindowText
20878 cdecl Win32SetWindowULong(ptr) os2_Win32SetWindowULong
20879 cdecl Win32SetWindowUShort(ptr) os2_Win32SetWindowUShort
20883 cdecl Win32ShowWindow(ptr) os2_Win32ShowWindow
20888 cdecl Win32Terminate(ptr) os2_Win32Terminate
20899 cdecl Win32WindowFromID(ptr) os2_Win32WindowFromID
20903 cdecl Win32SendDlgItemMsg(ptr) os2_Win32SendDlgItemMsg
20908 cdecl Win32CreateStdWindow(ptr) os2_Win32CreateStdWindow
20910 cdecl Win32DefDlgProc(ptr) os2_Win32DefDlgProc
20911 cdecl Win32DefWindowProc(ptr) os2_Win32DefWindowProc
20912 cdecl Win32DispatchMsg(ptr) os2_Win32DispatchMsg
20915 cdecl Win32GetMsg(ptr) os2_Win32GetMsg
20919 cdecl Win32PostMsg(ptr) os2_Win32PostMsg
20920 cdecl Win32SendMsg(ptr) os2_Win32SendMsg
20923 cdecl Win32DlgBox(ptr) os2_Win32DlgBox
20924 cdecl Win32LoadDlg(ptr) os2_Win32LoadDlg
20929 cdecl Win32SubclassWindow(ptr) os2_Win32SubclassWindow
20938 cdecl Win32SetPresParam(ptr) os2_Win32SetPresParam
20939 cdecl Win32QueryPresParam(ptr) os2_Win32QueryPresParam
20727 cdecl Win32DestroyPointer(ptr) os2_Win32DestroyPointer
20734 cdecl Win32DrawPointer(ptr) os2_Win32DrawPointer
20743 cdecl Win32FillRect(ptr) os2_Win32FillRect
20765 cdecl Win32InvalidateRect(ptr) os2_Win32InvalidateRect
20780 cdecl Win32LoadPointer(ptr) os2_Win32LoadPointer
20838 cdecl Win32QueryWindowProcess(ptr) os2_Win32QueryWindowProcess
20853 cdecl Win32SetCapture(ptr) os2_Win32SetCapture
20866 cdecl Win32SetPointer(ptr) os2_Win32SetPointer
20885 cdecl Win32StartTimer(ptr) os2_Win32StartTimer
20886 cdecl Win32StopTimer(ptr) os2_Win32StopTimer
20823 cdecl Win32QueryPointerPos(ptr) os2_Win32QueryPointerPos
20867 cdecl Win32SetPointerPos(ptr) os2_Win32SetPointerPos
20781 cdecl Win32LoadString(ptr) os2_Win32LoadString
