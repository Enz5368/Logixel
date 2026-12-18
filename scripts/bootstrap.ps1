$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '..')
New-Item .deps,.deps/notices -Force -ItemType Directory | Out-Null
function Fetch($url,$file){
    curl.exe --ca-native --fail --silent --show-error --location --retry 2 -o $file $url
    if($LASTEXITCODE){throw "Téléchargement impossible : $url"}
}
if(!(Test-Path .deps/mlt/CMakeLists.txt)){
    git clone --depth 1 --branch v7.42.0 https://github.com/mltframework/mlt.git .deps/mlt
    if($LASTEXITCODE){throw 'Sources MLT'}
}
if(!(Get-ChildItem .deps -Directory -Filter 'ffmpeg-*')){
    $asset='ffmpeg-n8.1.4-18-g22b33bc196-win64-lgpl-shared-8.1.zip'
    Fetch "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/autobuild-2026-12-13-12-49/$asset" .deps/ff-dist.zip
    if((Get-FileHash .deps/ff-dist.zip).Hash -ne '592f2e69cfe0ba612b2f2335cb6dbc01b08894271ad71fcef000d44d088e8786'){throw 'SHA-256 FFmpeg inattendu'}
    tar -xf .deps/ff-dist.zip -C .deps
    if($LASTEXITCODE){throw 'Extraction FFmpeg'}
}
foreach($p in 'libiconv-1.19.1-1','dlfcn-1.4.2-1','winpthreads-14.0.0.r98.g19f5121a2-1'){
    $file="mingw-w64-ucrt-x86_64-$p-any.pkg.tar.zst"
    if(!(Test-Path ".deps/$file")){Fetch "https://repo.msys2.org/mingw/ucrt64/$file" ".deps/$file"}
    tar -xf ".deps/$file" -C .deps
    if($LASTEXITCODE){throw "Extraction $p"}
}
if (!(Test-Path .deps/venv/Scripts/python.exe)) {
    python -m venv .deps/venv
    if ($LASTEXITCODE) {throw 'Création environnement Python'}
}
foreach($name in 'LGPL-3.0-only','GPL-3.0-only','LGPL-2.1-only','GCC-exception-3.1','BSD-3-Clause','Apache-2.0'){
    Fetch "https://raw.githubusercontent.com/spdx/license-list-data/main/text/$name.txt" ".deps/notices/$name.txt"
}
Fetch https://raw.githubusercontent.com/ggml-org/whisper.cpp/v1.8.2/LICENSE .deps/notices/whisper.cpp-LICENSE.txt
Fetch https://raw.githubusercontent.com/openai/whisper/main/LICENSE .deps/notices/whisper-LICENSE.txt
Fetch https://raw.githubusercontent.com/xuebinqin/U-2-Net/master/LICENSE .deps/notices/U-2-Net-LICENSE.txt
Fetch https://raw.githubusercontent.com/danielgatis/rembg/main/LICENSE.txt .deps/notices/rembg-LICENSE.txt
Fetch https://raw.githubusercontent.com/cisco/openh264/master/LICENSE .deps/notices/OpenH264-LICENSE.txt
Fetch https://raw.githubusercontent.com/qt/qtbase/v6.8.3/LICENSES/Qt-GPL-exception-1.0.txt .deps/notices/Qt-GPL-exceptions.txt
& .deps/venv/Scripts/python.exe -m pip install --use-feature=truststore pypdfium2==5.15.2 pillow-heif==1.9.0 pywin32 rawpy==0.28.0 onnxruntime==1.32.0 opencv-python-headless==4.13.0.92
if ($LASTEXITCODE) {throw 'Installation des lecteurs PDF et photo'}
