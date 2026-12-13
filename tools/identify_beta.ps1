# The early 2.0.0 development build kept the version in the game root.
# Only that exact build can migrate to the separate beta channel.
param([Parameter(Mandatory)][string]$GameFolder)
$ErrorActionPreference = 'Stop'
$marker = Join-Path $GameFolder 'Graphics/Beta.txt'
if ([IO.File]::Exists($marker)) { exit 0 }
$development = Join-Path $GameFolder 'update.txt'
$renderer = Join-Path $GameFolder 'ddraw.dll'
if (![IO.File]::Exists($development) -or ![IO.File]::Exists($renderer) -or
    (Get-FileHash -LiteralPath $development).Hash -ne '673f5790cb981c39f59dce3f0ace4d40a0d2fa8f358693bde30a73e05a763fd7' -or
    (Get-FileHash -LiteralPath $renderer).Hash -ne 'd6bac02f22bb4977c4dc5ec00ae0a65317fa4803a1ef5858f2082d5371b0dd2d') {
    exit 1
}
[IO.File]::Copy($development, $marker, $false)
