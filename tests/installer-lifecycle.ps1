# Run on a clean, elevated Windows 10/11 test machine. All writes belong to this MSI.
param([string]$Msi = 'out/Cam Subject Tracker Setup.msi')
$ErrorActionPreference = 'Stop'
$msiPath = (Resolve-Path $Msi).Path
$folder = Join-Path $env:ProgramFiles 'Cam Subject Tracker'
$key = 'Registry::HKEY_CLASSES_ROOT\CLSID\{61C3D992-B10C-4BC2-A019-3C74CE38B78A}'
$category = 'Registry::HKEY_CLASSES_ROOT\CLSID\{860BB310-5D01-11D0-BD3B-00A0C911CE86}\Instance\{61C3D992-B10C-4BC2-A019-3C74CE38B78A}'
$principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
if (!$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Run in an elevated x64 PowerShell on the test machine.' }
if ((Test-Path $key) -or (Test-Path $category) -or (Test-Path $folder)) { throw 'An existing camera or installation is present. Use a clean test machine.' }
$logs = Join-Path (Split-Path $msiPath) ('msi-test-' + [guid]::NewGuid().ToString('N'))
New-Item $logs -ItemType Directory | Out-Null
function Invoke-Msi($operation, $name) {
    $log = Join-Path $logs "$name.log"
    $argsLine = "$operation `"$msiPath`" /qn /norestart /l*v `"$log`""
    $run = Start-Process msiexec.exe -WindowStyle Hidden -Wait -PassThru -ArgumentList $argsLine
    if ($run.ExitCode -notin 0,3010) { throw "$name failed ($($run.ExitCode)). See $log" }
}
Invoke-Msi '/i' 'install'
try {
    & "$folder/virtual_cam_probe.exe" --registered
    if ($LASTEXITCODE) { throw 'Installed camera did not stream' }
    Invoke-Msi '/fa' 'repair'
    & "$folder/virtual_cam_probe.exe" --registered
    if ($LASTEXITCODE) { throw 'Repaired camera did not stream' }
} finally { Invoke-Msi '/x' 'uninstall' }
if ((Test-Path $key) -or (Test-Path $category) -or (Test-Path "$folder/CamSubjectCamera.dll")) {
    throw 'Uninstall left the camera registered or installed'
}
Write-Output "Install, repair, registered graph streaming and uninstall passed. Logs in $logs"
