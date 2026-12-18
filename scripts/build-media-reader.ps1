$ErrorActionPreference='Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $python=(Resolve-Path .deps/venv/Scripts/python.exe).Path
    & $python -m pip install --use-feature=truststore pyinstaller==6.22.3 opencv-python-headless==4.13.0.92
    if ($LASTEXITCODE) {throw 'Installation de PyInstaller impossible'}
    & $python -m PyInstaller --noconfirm --onedir --name media-reader --specpath build --workpath build/freeze --distpath build/helpers --collect-data cv2 --collect-all rawpy --collect-all onnxruntime --collect-all pypdfium2_raw --collect-all pillow_heif --copy-metadata pypdfium2 --copy-metadata pillow-heif scripts/import-visual.py
    if ($LASTEXITCODE) {throw 'Construction du lecteur de médias impossible'}
} finally {Pop-Location}
