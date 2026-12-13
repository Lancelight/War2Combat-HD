Unicode true
RequestExecutionLevel user
Name "Update War2Combat Remaster 2.x Beta"
OutFile "${OUTPUT}"
InstallDir "C:\War2Combat-Beta"
DirText "Select your War2Combat 2.x beta folder. Setup checks for newer beta versions and keeps your stable game separate."
Page directory chooseFolder
Page instfiles
ShowInstDetails show
Function .onInit
    IfFileExists "$EXEDIR\Warcraft II BNE.exe" 0 done
    StrCpy $INSTDIR "$EXEDIR"
done:
FunctionEnd

Function chooseFolder
    IfFileExists "$EXEDIR\Warcraft II BNE.exe" 0 done
    Abort
done:
FunctionEnd

Section
    IfFileExists "$INSTDIR\Warcraft II BNE.exe" 0 missing
    InitPluginsDir
    SetOutPath "$PLUGINSDIR"
    IfFileExists "$INSTDIR\Graphics\Beta.txt" beta
    File "identify_beta.ps1"
    nsExec::ExecToLog '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$PLUGINSDIR\identify_beta.ps1" -GameFolder "$INSTDIR"'
    Pop $0
    StrCmp $0 "0" beta
missing:
    MessageBox MB_OK|MB_ICONSTOP "Select a War2Combat 2.x beta installation." /SD IDOK
    SetErrorLevel 1
    Abort
beta:
    DetailPrint "Checking $INSTDIR for beta updates..."
    !include "close_combat.nsh"
    File "update_remaster.ps1"
    nsExec::ExecToLog '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$PLUGINSDIR\update_remaster.ps1" -GameFolder "$INSTDIR"'
    Pop $0
    StrCmp $0 "0" done
    SetErrorLevel 1
    Abort "Update stopped. See the details above."
done:
SectionEnd
