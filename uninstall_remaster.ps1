param([string]$GameFolder)
$ErrorActionPreference = 'Stop'

try {
    if (!$GameFolder) {
        $GameFolder = Read-Host 'Combat folder (press Enter for C:\War2Combat-Beta)'
        if (!$GameFolder) { $GameFolder = 'C:\War2Combat-Beta' }
    }
    $target = (Get-Item -LiteralPath ($GameFolder.Trim().Trim('"'))).FullName
    if (!(Test-Path -LiteralPath (Join-Path $target 'Graphics/Beta.txt') -PathType Leaf)) {
        throw 'Choose the folder containing your 2.0 beta.'
    }
    $first = $false
    $sessionLock = [Threading.Mutex]::new($false, 'Local\War2Combat-HD-Setup', [ref]$first)
    if (!$first) { throw 'Another Remaster setup is running. Wait for it to finish and try again.' }
    if (![IO.File]::Exists((Join-Path $target 'Warcraft II BNE.exe'))) {
        throw 'Choose the Combat folder containing Warcraft II BNE.exe.'
    }
    $running = Get-Process -Name 'Warcraft II BNE','War2CombatTest' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and [IO.Path]::GetDirectoryName($_.Path) -eq $target }
    if ($running) { throw 'Close Combat and run the uninstaller again.' }
    $root = Join-Path $target 'Remaster backups'
    $backups = @(if ([IO.Directory]::Exists($root)) {
        Get-ChildItem -Directory -LiteralPath $root |
            Where-Object { $_.Name -match '^[a-f0-9]{8}(-[a-f0-9]{4}){3}-[a-f0-9]{12}$' } |
            Sort-Object CreationTimeUtc -Descending
    })
    if (!$backups.Count) {
        Write-Host 'No installer backup was found in this Combat folder. For a manual installation, restore your original backup.'
        exit 0
    }
    $known = @{}
    $dirs = @{ Graphics=$true }
    foreach ($line in [IO.File]::ReadLines((Join-Path $PSScriptRoot 'game-files.sha256'))) {
        if ($line -notmatch '^([0-9a-f]{64})  ([\w .-]+(?:/[\w .-]+)*)$') { throw 'Invalid release file list.' }
        $name = $Matches[2]
        if ($name.Split('/') -contains '..') { throw 'Invalid release file path.' }
        $known[$name] = $Matches[1]
        $dir = [IO.Path]::GetDirectoryName($name)
        while ($dir) {
            $dirs[$dir.Replace('\','/')] = $true
            $dir = [IO.Path]::GetDirectoryName($dir)
        }
    }
    $restored = 0
    $removed = 0
    $kept = @{}
    foreach ($backup in $backups) {
        if ([IO.File]::Exists((Join-Path $backup.FullName 'uninstalled'))) { continue }
        if ([IO.File]::Exists((Join-Path $backup.FullName 'install.pending'))) {
            Write-Warning "Incomplete installation record. Kept backup at $($backup.FullName)"
            continue
        }
        $record = Join-Path $backup.FullName 'installed.json'
        if ([IO.File]::Exists($record)) {
            $receipt = Get-Content -Raw -LiteralPath $record | ConvertFrom-Json
        } else {
            # Version 1.0.3 recorded overwritten files only.
            $files = @(foreach ($name in $known.Keys) {
                if ([IO.File]::Exists((Join-Path $backup.FullName $name))) {
                    [pscustomobject]@{Name=$name; Exists=$true; Hash=$known[$name]; OriginalHash=$null}
                }
            })
            $receipt = @{Files=$files; Directories=@()}
            Write-Host 'Older backup found. Restoring backed up originals and keeping files whose origin was not recorded.'
        }
        foreach ($f in $receipt.Files) {
            if (!$known.ContainsKey($f.Name) -and $f.Name -ne 'plugin/HardwareCursor.w2p') { throw "Unexpected path in receipt: $($f.Name)" }
            if ($kept.ContainsKey($f.Name)) { continue }
            $to = Join-Path $target $f.Name
            $saved = Join-Path $backup.FullName $f.Name
            if ($f.Exists) {
                $original = (Get-FileHash -LiteralPath $saved).Hash
                if ($f.OriginalHash -and $original -ne $f.OriginalHash) { throw "Original backup failed verification: $saved" }
            }
            if (![IO.File]::Exists($to)) { continue }
            $current = (Get-FileHash -LiteralPath $to).Hash
            if ($f.Exists -and $current -eq $original) { continue }
            if ($current -ne $f.Hash) {
                Write-Host "Kept edited file: $to"
                $kept[$f.Name] = $true
                continue
            }
            if ($f.Exists) {
                $temp = Join-Path ([IO.Path]::GetDirectoryName($to)) ([guid]::NewGuid().ToString()+'.tmp')
                try {
                    [IO.File]::Copy($saved,$temp)
                    [IO.File]::Replace($temp,$to,[System.Management.Automation.Language.NullString]::Value)
                } finally { [IO.File]::Delete($temp) }
                $restored++
            } else {
                [IO.File]::Delete($to)
                $removed++
            }
        }
        foreach ($name in @($receipt.Directories | Sort-Object Length -Descending)) {
            if (!$dirs.ContainsKey($name)) { throw "Unexpected directory in receipt: $name" }
            $path = Join-Path $target $name
            if ([IO.Directory]::Exists($path) -and ![IO.Directory]::GetFileSystemEntries($path).Length) {
                [IO.Directory]::Delete($path)
            }
        }
        [IO.File]::WriteAllText((Join-Path $backup.FullName 'uninstalled'), '1')
    }
    Write-Host "Finished. Restored $restored original files and removed $removed installed files. Backups are in $root"
} catch {
    Write-Host "Uninstall stopped. $($_.Exception.Message)" -ForegroundColor Red
    exit 1
} finally {
    if ($sessionLock) { $sessionLock.Dispose() }
}
