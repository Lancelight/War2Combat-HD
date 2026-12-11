param([Parameter(Mandatory)][int]$GamePid, [Parameter(Mandatory)][string]$Version, [Parameter(Mandatory)][string]$InstalledVersion)
$ErrorActionPreference = 'Stop'
$ready = $null
$temp = $null
$closing = $false
try {
    foreach ($number in @($Version, $InstalledVersion)) {
        if ($number -notmatch '^\d{1,5}\.\d{1,5}\.\d{1,5}$') { throw 'Invalid version.' }
    }
    $game = Get-Process -Id $GamePid
    $folder = [IO.Path]::GetDirectoryName($game.MainModule.FileName)
    if (![IO.File]::Exists((Join-Path $folder 'Warcraft II BNE.exe'))) { throw 'Game folder unavailable.' }
    $ready = [Threading.EventWaitHandle]::OpenExisting("Local\War2Combat.Update.$GamePid")
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $repo = 'Lancelight/War2Combat-HD'
    $tag = "v$Version"
    $release = Invoke-RestMethod "https://api.github.com/repos/$repo/releases/tags/$tag" -Headers @{'User-Agent'='War2Combat Remaster'}
    if ($release.tag_name -cne $tag -or $release.draft -or $release.prerelease) { throw 'Release unavailable.' }
    $name = "War2Combat-Remaster-Update-from-$InstalledVersion.exe"
    if ($name -cnotin $release.assets.name) { $name = 'War2Combat-Remaster-Setup.exe' }
    $asset = @($release.assets | Where-Object { $_.name -ceq $name })
    if ($asset.Count -ne 1 -or $asset[0].digest -notmatch '^sha256:[0-9a-f]{64}$') { throw 'Verified update unavailable.' }
    $temp = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
    [void][IO.Directory]::CreateDirectory($temp)
    $file = Join-Path $temp $name
    (New-Object Net.WebClient).DownloadFile("https://github.com/$repo/releases/download/$tag/$name", $file)
    if ((Get-Item -LiteralPath $file).Length -ne $asset[0].size -or
        ('sha256:' + (Get-FileHash -LiteralPath $file).Hash) -ne $asset[0].digest) { throw 'Download verification failed.' }
    $closing = $true
    [void]$ready.Set()
    if (!$game.WaitForExit(90000)) { throw 'Combat is still running. Close it and try again.' }
    $setup = Start-Process -FilePath $file -ArgumentList "/S /D=$folder" -Wait -PassThru
    if ($setup.ExitCode -ne 0) { throw 'Setup failed. Run the mod installer to see the installation details.' }
    Start-Process -FilePath (Join-Path $folder 'Warcraft II BNE.exe') -WorkingDirectory $folder
} catch {
    if ($closing) {
        Add-Type -AssemblyName System.Windows.Forms
        [void][Windows.Forms.MessageBox]::Show($_.Exception.Message, 'War2Combat update')
    }
    exit 1
} finally {
    if ($ready) { $ready.Dispose() }
    if ($temp) { Remove-Item -LiteralPath $temp -Force -Recurse -ErrorAction SilentlyContinue }
}
