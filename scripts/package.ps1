param([string]$BuildDir = 'out/build')
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$root = (Resolve-Path .).Path
# A fresh stage prevents files from an older build leaking into a new MSI.
$stage = Join-Path $root ("out/package-" + [guid]::NewGuid().ToString("N"))
$qt = Join-Path $root '.build-tools/Qt/6.5.3/msvc2019_64/bin'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -all -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmake) { $cmake = $cmake.Source } else { $cmake = "$vs/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe" }
& $cmake --install $BuildDir --prefix $stage
if ($LASTEXITCODE) { throw 'Build/install failed' }
& "$qt/windeployqt.exe" --release --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime --qmldir apps/desktop "$stage/cam_tracker.exe"
if ($LASTEXITCODE) { throw 'Qt deployment failed' }
$crtVersion = (Get-Content "$vs/VC/Auxiliary/Build/Microsoft.VCRedistVersion.default.txt" -Raw).Trim()
$crt = @(Get-ChildItem "$vs/VC/Redist/MSVC/$crtVersion/x64" -Directory -Filter 'Microsoft.VC*.CRT')
if ($crt.Count -ne 1) { throw 'Install the Visual Studio x64 redistributable files' }
Copy-Item "$($crt[0].FullName)/*.dll" -Destination $stage
Copy-Item NOTICE.md,README.md,LICENSE -Destination $stage
New-Item "$stage/docs" -ItemType Directory -Force | Out-Null
Copy-Item docs/obs-validation.md,docs/virtual-camera.md,docs/validation-status.md -Destination "$stage/docs"
New-Item "$stage/licenses" -ItemType Directory -Force | Out-Null
Copy-Item .build-tools/classic/LICENSE "$stage/licenses/Microsoft-DirectShow.txt"
Copy-Item .build-tools/tracking/LICENSE "$stage/licenses/NanoDet-Apache-2.0.txt"
Copy-Item .build-tools/tracking/YoutuReID-LICENSE "$stage/licenses/Youtu-ReID-Apache-2.0.txt"
Copy-Item .build-tools/ort/LICENSE "$stage/licenses/ONNX-Runtime-MIT.txt"
Copy-Item .build-tools/ort/ThirdPartyNotices.txt "$stage/licenses/ONNX-Runtime-ThirdPartyNotices.txt"
python scripts/qt_notices.py "$stage/licenses"
if ($LASTEXITCODE) { throw 'Unable to collect Qt notices' }
$env:QT_QPA_PLATFORM = 'windows'
$env:QT_QUICK_BACKEND = 'software'
$smoke = Start-Process "$stage/cam_tracker.exe" -ArgumentList '--smoke-test' -WindowStyle Hidden -PassThru
if (!$smoke.WaitForExit(15000)) { $smoke.Kill(); throw 'Staged application startup timed out' }
if ($smoke.ExitCode -ne 0) { throw "Staged app startup failed with exit code $($smoke.ExitCode)" }
$msi = Join-Path $root 'out/Cam Subject Tracker Setup.msi'
$version = (Get-Content "$BuildDir/product-version.txt" -Raw).Trim()
& .build-tools/wix/wix.exe build -arch x64 -d "Stage=$stage" -d "ProductVersion=$version" installer/windows.wxs -o $msi
if ($LASTEXITCODE) { throw 'WiX packaging failed' }
Get-FileHash $msi
