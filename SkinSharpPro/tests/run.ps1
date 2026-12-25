param(
    [Parameter(Mandatory)][string]$VisualStudio,
    [Parameter(Mandatory)][ValidateSet('x64','Win32')][string]$Platform
)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$arch = if ($Platform -eq 'Win32') { 'x86' } else { 'x64' }
Import-Module "$VisualStudio\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $VisualStudio -DevCmdArguments "-arch=$arch -host_arch=x64" -SkipAutomaticLocation | Out-Null
$out = "bin\$Platform\Release"
rc.exe /nologo /fo "obj\skins-$Platform.res" examples\skins.rc
if ($LASTEXITCODE) {throw 'Resource compilation failed'}
foreach ($mode in 'static', 'dll') {
    if ($mode -eq 'static') {
        $lib = 'SkinSharpPro.lib'
        $flag = '/DSKINH_LIB'
    } else {
        $lib = 'SkinH_VC.lib'
        $flag = '/DTEST_SHARED'
    }
    Write-Host "$Platform $mode"
    cl.exe /nologo /EHsc /std:c++20 /MD /O2 /utf-8 $flag tests\smoke.cpp "obj\skins-$Platform.res" "$out\$lib" "/Foobj\smoke-$Platform.obj" "/Fe$out\test-$mode.exe"
    if ($LASTEXITCODE) {throw "Cannot link $mode"}
    & "$out\test-$mode.exe"
    if ($LASTEXITCODE) {throw "Smoke test failed ($mode)"}
    cl.exe /nologo /EHsc /std:c++20 /MD /O2 /utf-8 $flag tests\render.cpp "$out\$lib" "/Foobj\render-$Platform.obj" "/Fe$out\render-$mode.exe"
    if ($LASTEXITCODE) {throw "Cannot link render test ($mode)"}
    & "$out\render-$mode.exe"
    if ($LASTEXITCODE) {throw "Render test failed ($mode)"}
    cl.exe /nologo /EHsc /std:c++20 /MD /O2 /utf-8 $flag tests\edit.cpp "$out\$lib" "/Foobj\edit-$Platform.obj" "/Fe$out\edit-$mode.exe"
    if ($LASTEXITCODE) {throw "Cannot link edit test ($mode)"}
    & "$out\edit-$mode.exe"
    if ($LASTEXITCODE) {throw "Edit test failed ($mode)"}
}
foreach ($name in 'fixture', 'probe', 'frame') {
    cl.exe /nologo /EHsc /std:c++20 /MD /O2 /utf-8 "tests\$name.cpp" "/Foobj\$name-$Platform.obj" "/Feobj\$name-$Platform.exe"
    if ($LASTEXITCODE) {throw "Cannot build $name"}
}
& "obj\fixture-$Platform.exe" (Resolve-Path "$out\SkinH_VC.dll").Path
if ($LASTEXITCODE) {throw 'Password fixture failed'}
