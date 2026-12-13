# pmwin.spec - OS/2 Presentation Manager Window Subsystem
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
704 cdecl WinCalcFrameRect(long ptr long) os2_WinCalcFrameRect
716 cdecl WinCreateMsgQueue(long long) os2_WinCreateMsgQueue
726 cdecl WinDestroyMsgQueue(long) os2_WinDestroyMsgQueue
728 cdecl WinDestroyWindow(long) os2_WinDestroyWindow
729 cdecl WinDismissDlg(long long) os2_WinDismissDlg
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

# =========================================================================
# LX 32-BIT Thunks
# =========================================================================

20704 cdecl Win32CalcFrameRect(ptr) os2_Win32CalcFrameRect
20716 cdecl Win32CreateMsgQueue(ptr) os2_Win32CreateMsgQueue
20726 cdecl Win32DestroyMsgQueue(ptr) os2_Win32DestroyMsgQueue
20728 cdecl Win32DestroyWindow(ptr) os2_Win32DestroyWindow
20729 cdecl Win32DismissDlg(ptr) os2_Win32DismissDlg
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
