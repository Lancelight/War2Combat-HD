; Build with makensis -DPAYLOAD=<extracted mod folder> -DOUTPUT=<installer exe>.
Unicode true
RequestExecutionLevel user
Name "War2Combat Remaster"
OutFile "${OUTPUT}"
InstallDir "C:\War2Combat"
DirText "Close Warcraft II. Select the existing Combat folder that contains Warcraft II BNE.exe."
Page directory
Page instfiles
ShowInstDetails show
SetCompressor zlib

Section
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
