param([string]$GameFolder)
$ErrorActionPreference = 'Stop'

$menuTemp = $null
try {
    $payload = Join-Path $PSScriptRoot 'Game'
    $manifest = Join-Path $PSScriptRoot 'game-files.sha256'
    if (!(Test-Path -LiteralPath $manifest -PathType Leaf)) {
        throw 'Extract the entire playable release zip first, then run install_remaster.bat from the extracted folder.'
    }
    if (!$GameFolder) {
        $GameFolder = Read-Host 'Separate Combat copy for the beta (press Enter for C:\War2Combat-Beta)'
        if (!$GameFolder) { $GameFolder = 'C:\War2Combat-Beta' }
    }
    $target = (Get-Item -LiteralPath ($GameFolder.Trim().Trim('"'))).FullName
    if ((Test-Path -LiteralPath (Join-Path $target 'WorldHD/live-switch')) -and !(Test-Path -LiteralPath (Join-Path $target 'Graphics/Beta.txt'))) {
        throw 'This folder already contains Remaster. Choose a separate Combat copy for the beta.'
    }
    $betaUpgrade = [IO.File]::Exists((Join-Path $target 'Graphics/Beta.txt'))
    $first = $false
    $sessionLock = [Threading.Mutex]::new($false, 'Local\War2Combat-HD-Setup', [ref]$first)
    if (!$first) { throw 'Another Remaster setup is running. Wait for it to finish and try again.' }
    $exe = Join-Path $target 'Warcraft II BNE.exe'
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw "Choose the Combat folder that contains Warcraft II BNE.exe. Checked $target"
    }
    $version = switch ((Get-FileHash -LiteralPath $exe).Hash) {
        '9755a489e2c6b90ab1b88e799d5d332a9949b4e4f34c9639abcfe1529af7981c' { '5.0' }
        'cb852be461cebb03efdfdeeb65f67e6d5a279d97a13b11d09b366cba2e701cd7' { '4.6' }
        'ea4b621d85df5ce199c8224b42cc1b3ac1790ae9107fea51cbef537205db7436' { throw 'This is the original CD executable. Use the 4.6 installer option with plugins or GOG, or use the full 5.0 download.' }
        'c3d83429aa0c2200ad3f6ac141da8ae7213a7b196d1f70d4d84a6e607bd504bd' { '4.6' }
        default { throw 'Unrecognized Warcraft II BNE.exe. Choose a supported English Combat 4.6 or 5.0 installation.' }
    }
    Write-Host "Detected Combat $version."
    $running = Get-Process -Name 'Warcraft II BNE','War2CombatTest' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and [IO.Path]::GetDirectoryName($_.Path) -eq $target }
    if ($running) { throw 'Close Combat and run this installer again.' }

    $baseFile = Join-Path $PSScriptRoot 'Setup/patch-base.sha256'
    if ([IO.File]::Exists($baseFile)) {
        $baseHash = [IO.File]::ReadAllText($baseFile).Trim()
        if ((Get-FileHash -LiteralPath (Join-Path $target 'ddraw.dll')).Hash -ne $baseHash) {
            throw 'This patch requires the previous Remaster version. Use the full mod installer for this Combat folder.'
        }
    }

    $changes = @()
    Write-Host 'Checking the extracted files and your Combat installation...'
    foreach ($line in [IO.File]::ReadLines($manifest)) {
        if ($line -notmatch '^([0-9a-f]{64})  ([\w .-]+(?:/[\w .-]+)*)$') { throw 'Invalid release file list.' }
        $hash = $Matches[1]
        $name = $Matches[2]
        if ($name.Split('/') -contains '..') { throw 'Invalid release file path.' }
        $from = Join-Path $payload $name
        $to = Join-Path $target $name
        if ((Get-FileHash -LiteralPath $from).Hash -ne $hash) { throw "Extract the zip again. Integrity check failed for $name" }
        # Retain local display, hotkey and cursor preferences on a beta upgrade.
        if ($betaUpgrade -and $name -in @('ddraw.ini','Warcraft II BNE.ini','plugin/HardwareCursor.ini') -and [IO.File]::Exists($to)) { continue }
        if ($version -eq '4.6' -and $name -eq 'Warcraft II BNE.ini') { continue }
        if ($name -eq 'Warcraft II Config.exe') {
            if ($version -ne '5.0' -or ![IO.File]::Exists($to)) { continue }
            $configHash = (Get-FileHash -LiteralPath $to).Hash
            if ($configHash -ne '6a4ca918212298c1b54ef3681ddb52f392e86d82d80385de64af2831a70e326b' -and $configHash -ne $hash) {
                Write-Host 'Keeping the installed custom Combat configurator.'
                continue
            }
        }
        if ($name -eq 'War2Patch.mpq' -and ($version -eq '4.6' -or [IO.File]::Exists($to))) {
            $menuTemp = [IO.Path]::GetTempFileName()
            if ([IO.File]::Exists($to)) { [IO.File]::Copy($to, $menuTemp, $true) }
            else { [IO.File]::Delete($menuTemp) }
            $data = Join-Path $target 'War2Dat.mpq'
            $mergeArgs = @($menuTemp, $data, $from)
            if ($version -eq '5.0') { $mergeArgs += $version }
            & (Join-Path $PSScriptRoot 'Setup/merge_combat_menus.exe') @mergeArgs
            if ($LASTEXITCODE -ne 0) { throw 'Could not merge the remaster menus into this Combat patch.' }
            $from = $menuTemp
            $hash = (Get-FileHash -LiteralPath $from).Hash
        }
        $exists = [IO.File]::Exists($to)
        if ($exists) {
            $installed = (Get-FileHash -LiteralPath $to).Hash
            if ($installed -eq $hash) { continue }
        }
        $changes += [pscustomobject]@{ Name=$name; From=$from; To=$to; Exists=$exists; Hash=$hash; OriginalHash=$(if ($exists) { $installed }) }
    }
    $cursor = 'plugin/HardwareCursor.w2p'
    $disabled = Join-Path $target 'plugin/disabled/HardwareCursor.w2p'
    if (![IO.File]::Exists((Join-Path $target $cursor))) {
        if ([IO.File]::Exists($disabled)) {
            $changes += [pscustomobject]@{ Name=$cursor; From=$disabled; To=(Join-Path $target $cursor); Exists=$false; Hash=(Get-FileHash -LiteralPath $disabled).Hash; OriginalHash=$null }
        } else { Write-Warning 'The Combat hardware cursor plugin is missing. Custom cursors will be unavailable.' }
    }
    $directories = @('Graphics') + @($changes | ForEach-Object {
        $dir = [IO.Path]::GetDirectoryName($_.Name)
        while ($dir) {
            $dir.Replace('\','/')
            $dir = [IO.Path]::GetDirectoryName($dir)
        }
    })
    $created = @($directories | Sort-Object -Unique | Where-Object { ![IO.Directory]::Exists((Join-Path $target $_)) })
    if ($changes.Count -or $created.Count) {
        $backup = Join-Path $target ('Remaster backups\' + [guid]::NewGuid().ToString())
        [void][IO.Directory]::CreateDirectory($backup)
        $pending = Join-Path $backup 'install.pending'
        [IO.File]::WriteAllText($pending, '1')
        foreach ($c in $changes) {
            if ($c.Exists) {
                $copy = Join-Path $backup $c.Name
                [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($copy))
                [IO.File]::Copy($c.To,$copy)
            }
        }
        $applied = [Collections.ArrayList]::new()
        try {
            [void][IO.Directory]::CreateDirectory((Join-Path $target 'Graphics'))
            foreach ($c in $changes) {
                [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($c.To))
                $temp = Join-Path ([IO.Path]::GetDirectoryName($c.To)) ([guid]::NewGuid().ToString()+'.tmp')
                try {
                    [IO.File]::Copy($c.From,$temp)
                    if ($c.Exists) { [IO.File]::Replace($temp,$c.To,[System.Management.Automation.Language.NullString]::Value) }
                    else { [IO.File]::Move($temp,$c.To) }
                    [void]$applied.Add($c)
                } finally { [IO.File]::Delete($temp) }
            }
            $receipt = @{
                Files = @($changes | Select-Object Name,Exists,Hash,OriginalHash)
                Directories = $created
            }
            [IO.File]::WriteAllText($pending, (ConvertTo-Json -InputObject $receipt -Depth 4))
            [IO.File]::Move($pending, (Join-Path $backup 'installed.json'))
        } catch {
            $failure = $_
            $applied.Reverse()
            foreach ($c in $applied) {
                if ($c.Exists) { [IO.File]::Copy((Join-Path $backup $c.Name),$c.To,$true) }
                else { [IO.File]::Delete($c.To) }
            }
            throw $failure
        }
        Write-Host "Original files backed up in $backup"
    }
    Write-Host "Ready. Launch $exe"
    Write-Host 'During a match, open Menu to choose Classic or Remastered.'
} catch {
    Write-Host "Installation stopped. $($_.Exception.Message)" -ForegroundColor Red
    exit 1
} finally {
    if ($menuTemp) { [IO.File]::Delete($menuTemp) }
    if ($sessionLock) { $sessionLock.Dispose() }
}
