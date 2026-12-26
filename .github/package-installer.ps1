# Makes the Windows installer, from the folder left by package-windows.ps1 (Inno Setup 6)
param(
   [Parameter(Mandatory)] [string] $Version,
   [Parameter(Mandatory)] [string] $OutDir
)
$ErrorActionPreference = 'Stop'

$name = "AmigaEmu-$($Version -replace '[^\w.\-]', '_')-windows-x64"
$out = (Resolve-Path $OutDir).Path
$iscc = "${env:ProgramFiles(x86)}/Inno Setup 6/ISCC.exe"
if (-not (Test-Path $iscc)) { throw "Inno Setup 6 not found : $iscc" }

& $iscc /Qp "/DAppVersion=$($Version -replace '^v(?=\d)', '')" "/DSourceFolder=$out\$name" "/O$out" "/F$name-setup" "$PSScriptRoot\installer.iss"
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed ($LASTEXITCODE)" }
Write-Output "$out\$name-setup.exe"
