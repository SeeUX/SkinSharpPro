param([string]$EHome = 'C:\Program Files (x86)\e')
$ErrorActionPreference = 'Stop'
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) {throw 'Visual Studio with C++ tools is required.'}
$EHome = (Resolve-Path -LiteralPath $EHome).Path
foreach ($file in 'lib2.h','lang.h') {
    if (!(Test-Path -LiteralPath (Join-Path $EHome "sdk\cpp\elib\$file"))) {throw "E SDK header missing: $file. Check -EHome."}
}
Get-Command py.exe -ErrorAction Stop | Out-Null
& (Join-Path $PSScriptRoot 'SkinSharpPro\build.ps1')
if ($LASTEXITCODE) {throw 'C++ build failed.'}
$solution = Join-Path $PSScriptRoot 'SkinSharpProE\SkinSharpProE.slnx'
& "$vs\MSBuild\Current\Bin\MSBuild.exe" $solution /m:2 /p:Configuration=Release /p:Platform=x86 "/p:EHome=$EHome" /nologo /verbosity:minimal
if ($LASTEXITCODE) {throw 'E library build failed.'}
