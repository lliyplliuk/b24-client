# Qt LGPL notices shipped with every package; RuntimeNote names what else the package bundles.
param(
  [Parameter(Mandatory)][string]$Destination,
  [Parameter(Mandatory)][string]$RuntimeNote
)
$ErrorActionPreference = 'Stop'
$licenses = (New-Item -ItemType Directory -Force -Path $Destination).FullName
foreach ($name in @('LGPL-3.0-only.txt', 'GPL-3.0-only.txt')) {
  Invoke-WebRequest -Uri "https://raw.githubusercontent.com/qt/qtbase/v6.6.3/LICENSES/$name" `
    -OutFile (Join-Path $licenses $name) -TimeoutSec 30
}
@"
This application uses Qt 6.6.3 shared libraries under the GNU LGPL v3.
The corresponding Qt source packages are available from:
https://download.qt.io/archive/qt/6.6/6.6.3/submodules/
Qt Base and Qt WebSockets contain the source and third-party notices.
$RuntimeNote
"@ | Set-Content -LiteralPath (Join-Path $licenses 'THIRD-PARTY.txt') -Encoding utf8
