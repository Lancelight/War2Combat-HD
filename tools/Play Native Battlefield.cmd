@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "WAR2_NATIVE_SPRITE_TEST=1"
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $game=Start-Process -FilePath '.\Warcraft II BNE.exe' -WorkingDirectory (Get-Location).Path -PassThru; $capture=[System.Threading.EventWaitHandle]::new($false,[System.Threading.EventResetMode]::ManualReset,('Local\War2FrameCapture_'+$game.Id)); try { $game.WaitForExit() } finally { $capture.Dispose() }"
