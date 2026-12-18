param([string]$OutputDirectory = 'dist/Logixel-dev-win64')
$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$localTools=Join-Path (Get-Location) '.deps/mingw64/bin'
if (Test-Path "$localTools/gcc.exe") { $env:Path="$localTools;$env:Path" }
$mltCompiler=Split-Path (Get-Command gcc).Source
& "$PSScriptRoot/build.ps1" Release
& "$PSScriptRoot/build-media-reader.ps1"
& "$PSScriptRoot/install-speech.ps1"
$out=[IO.Path]::GetFullPath($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory))
$qt=(Resolve-Path .deps/qt/6.8.3/mingw_64).Path
$sdk=(Resolve-Path .deps/mlt-sdk).Path
$ff=(Get-ChildItem .deps -Directory -Filter 'ffmpeg-*' | Select-Object -First 1).FullName
$cc=(Resolve-Path .deps/qt/Tools/mingw1310_64/bin).Path
$env:Path="$qt/bin;$cc;"+$env:Path
foreach($dir in '','plugins/mlt','share/mlt-7','licenses'){
    New-Item -ItemType Directory -Force (Join-Path $out $dir) | Out-Null
}
if (Test-Path -LiteralPath 'asset/sound') {
    New-Item -ItemType Directory -Force "$out/asset" | Out-Null
    Copy-Item -LiteralPath 'asset/sound' -Destination "$out/asset" -Recurse -Force
}
Copy-Item build/qtkit/Release/Logixel.exe $out -Force
New-Item -ItemType Directory -Force "$out/speech" | Out-Null
Copy-Item .deps/speech/* "$out/speech" -Recurse -Force
Copy-Item .deps/segmentation/u2netp.onnx "$out/speech" -Force
New-Item -ItemType Directory -Force "$out/media-reader" | Out-Null
Copy-Item build/helpers/media-reader/* "$out/media-reader" -Recurse -Force
& "$qt/bin/windeployqt.exe" --release --no-translations --no-compiler-runtime --qmldir ui --plugindir "$out/plugins" "$out/Logixel.exe"
if($LASTEXITCODE){throw 'Déploiement Qt'}
if (!(Test-Path "$out/qml/QtCore/qtqmlcoreplugin.dll")) {
    New-Item -ItemType Directory -Force "$out/qml/QtCore" | Out-Null
    Copy-Item "$qt/qml/QtCore/*" "$out/qml/QtCore" -Recurse -Force
}
foreach($name in 'libgcc_s_seh-1.dll','libstdc++-6.dll'){Copy-Item "$cc/$name" $out -Force}
# The MLT modules require pthread_cond_timedwait64 and nanosleep64.
Copy-Item "$mltCompiler/libwinpthread-1.dll" $out -Force
Copy-Item "$ff/bin/*.dll","$ff/bin/ffmpeg.exe","$ff/bin/ffprobe.exe" $out -Force
Copy-Item (Get-ChildItem $sdk -Recurse -Filter 'libmlt-7.dll').FullName $out -Force
Copy-Item "$sdk/lib/mlt/*.dll" "$out/plugins/mlt" -Force
Copy-Item .deps/ucrt64/bin/libiconv-2.dll,.deps/ucrt64/bin/libdl.dll $out -Force
Copy-Item "$sdk/share/mlt/*",.deps/mlt/profiles "$out/share/mlt-7" -Recurse -Force
Copy-Item packaging/README.txt,packaging/LICENSES.txt,packaging/qt.conf $out -Force
Copy-Item .deps/mlt/COPYING "$out/licenses/MLT.txt" -Force
Copy-Item "$ff/LICENSE.txt" "$out/licenses/FFmpeg.txt" -Force
Copy-Item .deps/ucrt64/share/licenses/* "$out/licenses" -Recurse -Force
New-Item -ItemType Directory -Force "$out/licenses/Qt-SBOM","$out/licenses/MinGW" | Out-Null
Copy-Item "$qt/sbom/*" "$out/licenses/Qt-SBOM" -Recurse -Force
foreach ($lib in 'gcc','mingw-w64','winpthreads') {
    Copy-Item "$cc/../licenses/$lib" "$out/licenses/MinGW" -Recurse -Force
}
New-Item -ItemType Directory -Force "$out/licenses/OpenCV" | Out-Null
Get-ChildItem .deps/venv/Lib/site-packages -Directory -Filter opencv_python_headless-*.dist-info | Get-ChildItem -Filter 'LICENSE*' -File -Recurse | Copy-Item -Destination "$out/licenses/OpenCV" -Force
Copy-Item .deps/notices/* "$out/licenses" -Force
& "$out/ffmpeg.exe" -version | Out-File "$out/licenses/ffmpeg-build.txt" -Encoding utf8
if($LASTEXITCODE){throw 'FFmpeg indisponible'}
