# Makes the Windows zip of a release : executable, OpenAL, Visual C++ runtime, licenses
param(
   [Parameter(Mandatory)] [string] $BinDir,    # Folder with AmigaEmu.exe and OpenAL32.dll
   [Parameter(Mandatory)] [string] $Version,
   [Parameter(Mandatory)] [string] $OutDir
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot

$name = "AmigaEmu-$($Version -replace '[^\w.\-]', '_')-windows-x64"
$stage = Join-Path $OutDir $name
New-Item -ItemType Directory -Force "$stage/licenses" | Out-Null

Copy-Item "$BinDir/AmigaEmu.exe", "$BinDir/OpenAL32.dll", "$root/README.md", "$root/LICENSE" $stage
Copy-Item "$root/openal-soft/COPYING" "$stage/licenses/openal-soft.txt"
Copy-Item "$root/SDL/LICENSE.txt" "$stage/licenses/SDL.txt"
Copy-Item "$root/imgui/LICENSE.txt" "$stage/licenses/imgui.txt"

# Visual C++ runtime : runs without installing the redistributable
$vs = & "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -version '[17.0,18.0)' -property installationPath
$crt = Get-Item "$vs/VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT" | Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { throw "Visual C++ runtime not found in $vs" }
foreach ($dll in 'msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') { Copy-Item "$($crt.FullName)/$dll" $stage }

Compress-Archive -Path $stage -DestinationPath "$OutDir/$name.zip" -Force
Write-Output "$OutDir/$name.zip"
