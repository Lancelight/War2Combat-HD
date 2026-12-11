File "close_combat.ps1"
nsExec::ExecToLog '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$PLUGINSDIR\close_combat.ps1" -GameFolder "$INSTDIR"'
Pop $0
StrCmp $0 "0" combatClosed
StrCmp $0 "2" 0 checkFailed
DetailPrint "Warcraft II is running in the selected folder."
MessageBox MB_OKCANCEL|MB_ICONINFORMATION|MB_DEFBUTTON2 "Warcraft II needs to close before this update can install. Save your game first.$\r$\n$\r$\nClick OK to close Warcraft II and continue, or Cancel to keep playing." /SD IDCANCEL IDCANCEL closeCancelled
requestClose:
nsExec::ExecToLog '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$PLUGINSDIR\close_combat.ps1" -GameFolder "$INSTDIR" -RequestClose'
Pop $0
StrCmp $0 "0" combatClosed
StrCmp $0 "2" 0 checkFailed
MessageBox MB_RETRYCANCEL|MB_ICONINFORMATION "Warcraft II is still open. Finish closing it, then click Retry to continue." /SD IDCANCEL IDRETRY requestClose
closeCancelled:
SetErrorLevel 2
Quit
checkFailed:
SetErrorLevel 1
Abort "Could not check whether Warcraft II is running."
combatClosed:
