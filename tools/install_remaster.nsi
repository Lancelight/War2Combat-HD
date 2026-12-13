; Build with makensis -DPAYLOAD=<extracted mod folder> -DOUTPUT=<installer exe>.
Unicode true
RequestExecutionLevel user
Name "War2Combat Remaster 2.0 Beta 1"
OutFile "${OUTPUT}"
InstallDir "C:\War2Combat-Beta"
DirText "Select a separate copy of English Combat that contains Warcraft II BNE.exe. Keep your stable game in its own folder."
Page directory
Page instfiles
ShowInstDetails show
SetCompressor zlib

Section
    IfFileExists "$INSTDIR\WorldHD\live-switch" 0 ready
    IfFileExists "$INSTDIR\Graphics\Beta.txt" ready
    MessageBox MB_OK|MB_ICONSTOP "This folder already contains Remaster. Choose a separate Combat copy for the beta." /SD IDOK
    SetErrorLevel 1
    Abort
ready:
    InitPluginsDir
    SetOutPath "$PLUGINSDIR"
    !include "close_combat.nsh"
    File "${PAYLOAD}/install_remaster.ps1"
    File "${PAYLOAD}/game-files.sha256"
    File /r "${PAYLOAD}/Setup"
    File /r "${PAYLOAD}/Game"
    nsExec::ExecToLog '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$PLUGINSDIR\install_remaster.ps1" -GameFolder "$INSTDIR"'
    Pop $0
    StrCmp $0 "0" done
    SetErrorLevel 1
    Abort "Installation stopped. See the details above."
done:
SectionEnd
