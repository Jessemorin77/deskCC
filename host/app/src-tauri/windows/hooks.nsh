; Installs WCH's CH340 USB-serial driver, so a PC that has never seen a DeskCC finds it straight away.
; The driver files come from fetch-ch340-driver.ps1 (run it before `npx tauri build`).
;
; DeskCC itself installs per user, without admin rights. Drivers need them, so Windows asks once,
; and only on PCs that don't have the driver yet.

!define CH340_DIR "${__FILEDIR__}\ch340"
!if /FileExists "${CH340_DIR}\CH341SER.INF"
  !define HAVE_CH340
!else
  !warning "windows/ch340 is missing: this installer will not include the CH340 driver"
!endif

!macro NSIS_HOOK_POSTINSTALL
  !ifdef HAVE_CH340
    ; The installer is a 32-bit program: Sysnative is how it sees the real System32.
    IfFileExists "$WINDIR\Sysnative\DriverStore\FileRepository\ch341ser.inf_*" ch340_done
    DetailPrint "Installing the USB driver for the DeskCC device..."
    SetOutPath "$PLUGINSDIR\ch340"
    File /r "${CH340_DIR}\*"
    SetOutPath "$INSTDIR"
    ; Elevated, cmd.exe starts as the 64-bit one, where a bare "pnputil" is found. Not elevated
    ; separately (already admin), it may be the 32-bit one, which needs Sysnative.
    ExecShellWait "runas" "$SYSDIR\cmd.exe" '/c "if exist "$WINDIR\Sysnative\pnputil.exe" ("$WINDIR\Sysnative\pnputil.exe" /add-driver "$PLUGINSDIR\ch340\CH341SER.INF" /install) else (pnputil.exe /add-driver "$PLUGINSDIR\ch340\CH341SER.INF" /install)"' SW_HIDE
    IfFileExists "$WINDIR\Sysnative\DriverStore\FileRepository\ch341ser.inf_*" ch340_done
    MessageBox MB_OK|MB_ICONEXCLAMATION "DeskCC is installed, but its USB driver is not, so the PC may not find your device.$\n$\nRun this installer again and choose Yes when Windows asks for permission." /SD IDOK
    ch340_done:
  !endif
!macroend
