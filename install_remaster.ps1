param([string]$GameFolder)
$ErrorActionPreference = 'Stop'

try {
    $payload = Join-Path $PSScriptRoot 'Game'
    $manifest = Join-Path $PSScriptRoot 'game-files.sha256'
    if (!(Test-Path -LiteralPath $manifest -PathType Leaf)) {
        throw 'Extract the entire playable release zip first, then run install_remaster.bat from the extracted folder.'
    }
    if (!$GameFolder) {
        $GameFolder = Read-Host 'Combat folder (press Enter for C:\War2Combat)'
        if (!$GameFolder) { $GameFolder = 'C:\War2Combat' }
    }
    $target = (Get-Item -LiteralPath ($GameFolder.Trim().Trim('"'))).FullName
    $first = $false
    $sessionLock = [Threading.Mutex]::new($false, 'Local\War2Combat-HD-Setup', [ref]$first)
    if (!$first) { throw 'Another Remaster setup is running. Wait for it to finish and try again.' }
    $exe = Join-Path $target 'Warcraft II BNE.exe'
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw "Choose the Combat folder that contains Warcraft II BNE.exe. Checked $target"
    }
    if ((Get-FileHash -LiteralPath $exe).Hash -ne '9755a489e2c6b90ab1b88e799d5d332a9949b4e4f34c9639abcfe1529af7981c') {
        throw 'This executable differs from the supported Combat build. Choose a compatible Combat installation.'
    }
    $running = Get-Process -Name 'Warcraft II BNE','War2CombatTest' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and [IO.Path]::GetDirectoryName($_.Path) -eq $target }
    if ($running) { throw 'Close Combat and run this installer again.' }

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
        $exists = [IO.File]::Exists($to)
        if ($exists) {
            $installed = (Get-FileHash -LiteralPath $to).Hash
            if ($installed -eq $hash) { continue }
            if ($name -eq 'War2Patch.mpq' -and $installed -notin @('453e98aa3fb3629458845399f4b7daeca6999630335ae740d8fe4d9418cdc94b','f2ddb0948276dbb983d865796416a828061319e54d0a5cb9621b0ed62a5866cd')) {
                throw 'Your installation has a custom War2Patch.mpq. Choose a clean Combat installation to preserve that patch.'
            }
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
    if ($sessionLock) { $sessionLock.Dispose() }
}
