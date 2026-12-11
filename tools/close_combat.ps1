param([Parameter(Mandatory)][string]$GameFolder, [switch]$RequestClose)
$ErrorActionPreference = 'Stop'
try {
    $folder = [IO.Path]::GetFullPath($GameFolder).TrimEnd('\')
    $games = @(Get-Process -Name 'Warcraft II BNE','War2CombatTest' -ErrorAction SilentlyContinue | Where-Object {
        $_.Path -and [IO.Path]::GetDirectoryName($_.Path) -eq $folder
    })
    if (!$games.Count) { exit 0 }
    if ($RequestClose) {
        foreach ($game in $games) {
            if (!$game.HasExited) { [void]$game.CloseMainWindow() }
        }
        foreach ($game in $games) {
            if (!$game.WaitForExit(15000)) { exit 2 }
        }
        exit 0
    }
    exit 2
} catch {
    Write-Host $_.Exception.Message
    exit 1
}
