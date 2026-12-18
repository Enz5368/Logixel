$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$qt = Join-Path $root '.deps/qt/6.8.3/mingw_64'
$sdk = Join-Path $root '.deps/mlt-sdk'
$ffmpeg = Get-ChildItem "$root/.deps/ffmpeg-*/bin/ffmpeg.exe" | Select-Object -First 1
if (!$ffmpeg) { throw 'FFmpeg manque dans .deps.' }
$env:LOGIXEL_FFMPEG_BIN = $ffmpeg.DirectoryName
$env:LOGIXEL_PYTHON = "$root/.deps/venv/Scripts/python.exe"
$env:LOGIXEL_IMPORT_VISUAL = "$PSScriptRoot/import-visual.py"
$env:LOGIXEL_SPEECH = "$root/.deps/speech"
$env:LOGIXEL_SOUNDS = "$root/asset/sound"
$env:LOGIXEL_MASK = "$root/.deps/segmentation/u2netp.onnx"
$env:LOGIXEL_MLT_DATA = "$sdk/share/mlt"
$env:LOGIXEL_MLT_PLUGINS = "$sdk/lib/mlt"
$env:MLT_PROFILES_PATH = "$root/.deps/mlt/profiles"
$env:QT_PLUGIN_PATH = "$qt/plugins"
$env:QML_IMPORT_PATH = "$qt/qml"
$env:Path = "$sdk;$env:LOGIXEL_FFMPEG_BIN;$root/.deps/mingw64/bin;$root/.deps/ucrt64/bin;$qt/bin;$root/.deps/qt/Tools/mingw1310_64/bin;$env:Path"
$app = "$root/build/dev/Release/Logixel.exe"
if ($args.Count) {
    & $app @args | Out-Host
    exit $LASTEXITCODE
}
Start-Process -FilePath $app
