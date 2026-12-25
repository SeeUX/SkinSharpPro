param(
    [switch]$Test,
    [switch]$IncludeDebug,
    [switch]$Package,
    [string]$ReferenceDir
)
$ErrorActionPreference = 'Stop'
if ($ReferenceDir) {
    $ReferenceDir = (Resolve-Path -LiteralPath $ReferenceDir).Path
    $Test = $true
}
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) {throw 'Cannot find Visual Studio with C++ tools'}
Push-Location -LiteralPath $PSScriptRoot
try {
    $config = @('Release')
    if ($IncludeDebug) {$config += 'Debug'}
    foreach ($mode in $config) {
        foreach ($arch in 'x64', 'x86') {
            & "$vs\MSBuild\Current\Bin\MSBuild.exe" SkinSharpPro.slnx /m:2 "/p:Configuration=$mode" "/p:Platform=$arch" /nologo /verbosity:minimal
            if ($LASTEXITCODE) {throw "Build failed ($arch $mode)"}
        }
    }
    if ($Test) {
        $env:PYTHONUTF8 = '1'
        py -B tests\fixture.py
        if ($LASTEXITCODE) {throw 'Fixture creation failed'}
        foreach ($platform in 'x64', 'Win32') {
            # Isolate the architecture-specific MSVC environment.
            & (Get-Process -Id $PID).Path -NoProfile -File tests\run.ps1 -VisualStudio $vs -Platform $platform
            if ($LASTEXITCODE) {throw "Tests failed ($platform)"}
        }
        $refArgs = @()
        if ($ReferenceDir) {
            & obj\fixture-x64.exe "$ReferenceDir\SkinH_VC.dll"
            if ($LASTEXITCODE) {throw 'Reference fixture failed'}
            py -B tests\compare.py $ReferenceDir
            if ($LASTEXITCODE) {throw 'Slice comparison failed'}
            $refArgs += $ReferenceDir
        }
        py -B tests\frame_check.py @refArgs
        if ($LASTEXITCODE) {throw 'Frame test failed'}
        $demo = Start-Process -FilePath 'bin\x64\Release\SkinSharpDemo.exe' -WindowStyle Hidden -ArgumentList '--snapshot' -PassThru
        if (!$demo.WaitForExit(10000) -or $demo.ExitCode) {throw 'Demo snapshot failed'}
        if ((Get-FileHash obj\banner.bmp).Hash -ne (Get-FileHash obj\reset.bmp).Hash) {
            throw 'Demo reset did not restore the initial appearance'
        }
        Add-Type -AssemblyName System.Drawing
        $photos = @{'banner'='banner';'black'='black';'bold'='bold';'system'='system';'custom'='custom';'new-1'='frame-banner';'new-3'='frame-black';'newmenu-1'='frame-menu'}
        foreach ($src in $photos.Keys) {
            $bmp = [Drawing.Bitmap]::new((Resolve-Path "obj\$src.bmp").Path)
            try {
                $bmp.Save((Join-Path $PSScriptRoot "docs\$($photos[$src]).png"),[Drawing.Imaging.ImageFormat]::Png)
            } finally { $bmp.Dispose() }
        }
    }
    if ($Package) {
        $dest = 'dist\SkinSharpPro'
        foreach ($platform in 'x64','Win32') {
            New-Item -ItemType Directory -Force -Path "$dest\$platform" | Out-Null
            foreach ($file in 'SkinH_VC.dll','SkinH_VC.lib','SkinSharpPro.lib','SkinSharpDemo.exe') {
                Copy-Item -LiteralPath "bin\$platform\Release\$file" -Destination "$dest\$platform"
            }
        }
        Copy-Item -LiteralPath 'SkinH.h','README.md' -Destination $dest
        Compress-Archive -Path $dest -DestinationPath dist\SkinSharpPro.zip -Force
    }
} finally { Pop-Location }
