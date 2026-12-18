$ErrorActionPreference='Stop'
$dest=Join-Path $PSScriptRoot '../.deps/speech'
New-Item $dest -ItemType Directory -Force | Out-Null
function Fetch-Verified($url,$path,$sha) {
    if ((Test-Path $path) -and (Get-FileHash $path).Hash -eq $sha) {return}
    curl.exe --ca-native --fail -L --retry 2 -o "$path.part" $url
    if ($LASTEXITCODE -or (Get-FileHash "$path.part").Hash -ne $sha) {throw "Téléchargement invalide : $url"}
    Move-Item -LiteralPath "$path.part" -Destination $path -Force
}
$archive=Join-Path $dest '../whisper-x64.zip'
Fetch-Verified 'https://github.com/ggml-org/whisper.cpp/releases/download/v1.8.2/whisper-bin-x64.zip' $archive 'b1514ebc099765e39fa37eb780b92a140a94c86bb0b3b3d98226b38825979732'
Expand-Archive -LiteralPath $archive -DestinationPath $dest -Force
$maskDir=Join-Path $dest '../segmentation'
New-Item $maskDir -ItemType Directory -Force | Out-Null
Fetch-Verified 'https://github.com/danielgatis/rembg/releases/download/v0.0.0/u2netp.onnx' "$maskDir/u2netp.onnx" '309c8469258dda742793dce0ebea8e6dd393174f89934733ecc8b14c76f4ddd8'
Fetch-Verified 'https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.bin' "$dest/ggml-base.bin" '60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe'
