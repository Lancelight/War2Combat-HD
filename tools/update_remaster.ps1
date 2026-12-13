[CmdletBinding(DefaultParameterSetName='Notice')]
param(
    [Parameter(Mandatory,ParameterSetName='Notice')][int]$GamePid,
    [Parameter(Mandatory,ParameterSetName='Notice')][string]$Version,
    [Parameter(Mandatory,ParameterSetName='Notice')][string]$InstalledVersion,
    [Parameter(Mandatory,ParameterSetName='Manual')][string]$GameFolder
)
$ErrorActionPreference = 'Stop'
$ready = $null
$temp = $null
$closing = $false
try {
    $manual = $PSCmdlet.ParameterSetName -eq 'Manual'
    if ($manual) {
        $folder = (Get-Item -LiteralPath $GameFolder).FullName
    } else {
        foreach ($number in @($Version, $InstalledVersion)) {
            if ($number -notmatch '^\d{1,5}\.\d{1,5}\.\d{1,5}$') { throw 'Invalid version.' }
        }
        $game = Get-Process -Id $GamePid
        $folder = [IO.Path]::GetDirectoryName($game.MainModule.FileName)
        $ready = [Threading.EventWaitHandle]::OpenExisting("Local\War2Combat.Update.$GamePid")
    }
    if (![IO.File]::Exists((Join-Path $folder 'Warcraft II BNE.exe'))) { throw 'Select the Combat folder containing Warcraft II BNE.exe.' }
    if (Test-Path -LiteralPath (Join-Path $folder 'Graphics/Beta.txt')) {
        throw 'Use the separate beta release download to update this folder.'
    }
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $repo = 'Lancelight/War2Combat-HD'
    $endpoint = if ($manual) { 'latest' } else { "tags/v$Version" }
    $release = Invoke-RestMethod "https://api.github.com/repos/$repo/releases/$endpoint" -Headers @{'User-Agent'='War2Combat Remaster'}
    $tag = $release.tag_name
    if ($tag -notmatch '^v\d{1,5}\.\d{1,5}\.\d{1,5}$' -or (!$manual -and $tag -cne "v$Version") -or $release.draft -or $release.prerelease) { throw 'Release unavailable.' }
    $name = 'War2Combat-Remaster-Setup.exe'
    $renderer = Join-Path $folder 'ddraw.dll'
    if ([IO.File]::Exists($renderer)) {
        $baseLabel = 'base-sha256:' + (Get-FileHash -LiteralPath $renderer).Hash
        foreach ($candidate in $release.assets) {
            if ($candidate.label -eq $baseLabel -and $candidate.name -cmatch '^War2Combat-Remaster-Update-from-\d+\.\d+\.\d+\.exe$') {
                $name = $candidate.name
                break
            }
        }
    }
    Write-Host "Downloading $name for $tag..."
    $asset = @($release.assets | Where-Object { $_.name -ceq $name })
    if ($asset.Count -ne 1 -or $asset[0].digest -notmatch '^sha256:[0-9a-f]{64}$') { throw 'Verified update unavailable.' }
    $temp = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
    [void][IO.Directory]::CreateDirectory($temp)
    $file = Join-Path $temp $name
    (New-Object Net.WebClient).DownloadFile("https://github.com/$repo/releases/download/$tag/$name", $file)
    if ((Get-Item -LiteralPath $file).Length -ne $asset[0].size -or
        ('sha256:' + (Get-FileHash -LiteralPath $file).Hash) -ne $asset[0].digest) { throw 'Download verification failed.' }
    if (!$manual) {
        $closing = $true
        [void]$ready.Set()
        if (!$game.WaitForExit(90000)) { throw 'Combat is still running. Close it and try again.' }
    }
    $setup = Start-Process -FilePath $file -ArgumentList "/S /D=$folder" -Wait -PassThru
    if ($setup.ExitCode -ne 0) { throw 'Setup failed. Run the mod installer to see the installation details.' }
    if (!$manual) { Start-Process -FilePath (Join-Path $folder 'Warcraft II BNE.exe') -WorkingDirectory $folder }
} catch {
    Write-Host $_.Exception.Message
    if ($closing) {
        Add-Type -AssemblyName System.Windows.Forms
        [void][Windows.Forms.MessageBox]::Show($_.Exception.Message, 'War2Combat update')
    }
    exit 1
} finally {
    if ($ready) { $ready.Dispose() }
    if ($temp) { Remove-Item -LiteralPath $temp -Force -Recurse -ErrorAction SilentlyContinue }
}
