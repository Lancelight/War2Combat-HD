Unicode true
RequestExecutionLevel user
Name "Update War2Combat Remaster"
OutFile "${OUTPUT}"
InstallDir "C:\War2Combat"
DirText "Close Warcraft II and select your existing Combat folder. Setup will download and install the latest Remaster."
Page directory
Page instfiles
ShowInstDetails show
Section
    InitPluginsDir
    SetOutPath "$PLUGINSDIR"
    !include "close_combat.nsh"
    File "update_remaster.ps1"
    nsExec::ExecToLog '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$PLUGINSDIR\update_remaster.ps1" -GameFolder "$INSTDIR"'
    Pop $0
    StrCmp $0 "0" done
    SetErrorLevel 1
    Abort "Update stopped. See the details above."
done:
SectionEnd
