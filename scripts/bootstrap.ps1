$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
function Run([scriptblock]$Action) {
    & $Action
    if ($LASTEXITCODE -ne 0) { throw "Dependency command failed: $Action" }
}
# Source revisions are immutable. Sparse checkout keeps the Microsoft SDK sample small.
function Checkout($name, $url, $revision, $subdir) {
    $dir = ".build-tools/$name"
    if (!(Test-Path "$dir/.git")) { Run { git init $dir }; Run { git -C $dir remote add origin $url } }
    $current = git -C $dir rev-parse --verify --quiet HEAD
    if ($current -eq $revision) { return }
    Run { git -C $dir fetch --filter=blob:none --depth 1 origin $revision }
    if ($subdir) { Run { git -C $dir sparse-checkout set $subdir } }
    Run { git -C $dir checkout --detach $revision }
}
Checkout 'googletest' 'https://github.com/google/googletest.git' 'b514bdc898e2951020cbdca1304b75f5950d1f59' ''
Checkout 'classic' 'https://github.com/microsoft/Windows-classic-samples.git' '434f6002bdf9cf9829406c3ff2b33387982d6168' 'Samples/Win7Samples/multimedia/directshow/baseclasses'
if (!(Test-Path '.build-tools/Qt/6.5.3/msvc2019_64/bin/windeployqt.exe')) {
    Run { python -m venv .build-tools/venv }
    $python = '.build-tools/venv/Scripts/python.exe'
    Run { & $python -m pip install aqtinstall==3.1.21 }
    Run { & $python -m aqt install-qt windows desktop 6.5.3 win64_msvc2019_64 -O .build-tools/Qt --archives qtbase qtdeclarative qtshadertools qtsvg qttools }
}
if (!(Test-Path '.build-tools/wix/wix.exe')) {
    Run { dotnet tool install wix --version 5.0.2 --tool-path .build-tools/wix }
}
& "$PSScriptRoot/tracking-dependencies.ps1"
