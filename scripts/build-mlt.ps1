$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$ff = (Get-ChildItem .deps -Directory -Filter 'ffmpeg-*' | Select-Object -First 1).FullName
$support = (Resolve-Path .deps/ucrt64).Path
$prefix = Join-Path (Resolve-Path .deps) 'mlt-sdk'
$disabled = 'DECKLINK FREI0R GDK JACKRACK KDENLIVE MOVIT NORMALIZE OLDFILM OPENFX PLACEBO PLUS PLUSGPL QT6 RESAMPLE RTAUDIO RUBBERBAND RNNOISE SDL2 SOX VIDSTAB VORBIS XINE XML' -split ' ' | ForEach-Object {"-DMOD_$_=OFF"}
cmake -S .deps/mlt -B build/engine -G Ninja "-DCMAKE_INSTALL_PREFIX=$prefix" "-DCMAKE_PREFIX_PATH=$support;$ff" "-DCMAKE_DL_LIBS=$support/lib/libdl.a" "-DPKG_CONFIG_EXECUTABLE=$((Get-Command pkgconf).Source)" -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DCMAKE_BUILD_TYPE=Release -DGPL=OFF -DGPL3=OFF -DCLANG_FORMAT=OFF -DUSE_AVDEVICE=OFF @disabled
if ($LASTEXITCODE) {throw 'Configuration MLT'}
cmake --build build/engine --target mltcore mltavformat --parallel 8
if ($LASTEXITCODE) {throw 'Compilation MLT'}
foreach ($part in 'src/framework','src/modules/core','src/modules/avformat') {
    cmake --install "build/engine/$part"
    if ($LASTEXITCODE) {throw "Installation MLT $part"}
}
