$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
function Get-LockedFile($url, $file, $sha256) {
    if (!(Test-Path $file) -or (Get-FileHash $file).Hash -ne $sha256) {
        curl.exe --fail --location --silent --show-error --retry 2 $url -o "$file.part"
        if ($LASTEXITCODE) { throw "Unable to download $url" }
        if ((Get-FileHash "$file.part").Hash -ne $sha256) { throw "Unexpected SHA-256 for $file" }
        Move-Item "$file.part" $file -Force
    }
}
New-Item .build-tools/ort,.build-tools/tracking -ItemType Directory -Force | Out-Null
$sdk = 'https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.20.1/microsoft.ml.onnxruntime.1.20.1.nupkg'
Get-LockedFile $sdk .build-tools/ort/runtime.nupkg '9C32108E9A1C78B090A95C2A219F244DD5F067D4CAF68FB0F967103F3F20839C'
$archive = (Resolve-Path .build-tools/ort/runtime.nupkg).Path
tar.exe -xf $archive -C .build-tools/ort build/native/include runtimes/win-x64/native LICENSE ThirdPartyNotices.txt
if ($LASTEXITCODE) { throw 'Unable to unpack ONNX Runtime' }
$revision = '48b10fa505aeb51fbd127fc60a5c660040e823b7'
$path = "opencv/opencv_zoo/$revision/models/object_detection_nanodet"
Get-LockedFile "https://media.githubusercontent.com/media/$path/object_detection_nanodet_2022nov.onnx" .build-tools/tracking/person.onnx '4B82DA9944B88577175EE23A459DCE2E26E6E4BE573DEF65B1055DC2D9720186'
Get-LockedFile "https://raw.githubusercontent.com/$path/LICENSE" .build-tools/tracking/LICENSE 'CFC7749B96F63BD31C3C42B5C471BF756814053E847C10F3EB003417BC523D30'
