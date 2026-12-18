param([string]$Name = ("Logixel-"+(Get-Date -Format yyyyMMdd-HHmmss)))
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
if ($Name -notmatch '^[a-zA-Z0-9_-]+$') { throw 'Nom de dossier invalide' }
$out = "dist/$Name"
if ((Test-Path $out) -or (Test-Path "$out.zip")) { throw "Sortie existante : $out" }
$bash='C:\msys64\usr\bin\bash.exe'
if (!(Test-Path $bash)) {
    winget install --id MSYS2.MSYS2 -e --location C:\msys64
    if ($LASTEXITCODE) {throw 'Installation MSYS2'}
}
$env:Path="C:\msys64\ucrt64\bin;$env:Path"
if (!((Test-Path C:\msys64\ucrt64\bin\Qt6Quick.dll) -and (Get-Command gcc,cmake,ninja,pkgconf,windeployqt -ErrorAction SilentlyContinue).Count -eq 5)) {
    & $bash -lc 'pacman -Syu --noconfirm'
    & $bash -lc 'pacman -Syu --noconfirm'
    if ($LASTEXITCODE) {throw 'Mise à jour MSYS2'}
    & $bash -lc 'pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,qt6-base,qt6-declarative,qt6-svg,qt6-tools}'
    if ($LASTEXITCODE) {throw 'Installation UCRT64'}
}
& "$PSScriptRoot/bootstrap.ps1"
& "$PSScriptRoot/build-mlt.ps1"
& "$PSScriptRoot/package-onedir.ps1" -OutputDirectory $out
powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts/test-onedir.ps1 $out
if ($LASTEXITCODE) {throw 'Recette en échec'}
powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts/test-workspace.ps1 $out
if ($LASTEXITCODE) {throw 'Recette espace de travail en échec'}
tar.exe -a -cf "$out.zip" -C dist $Name
if ($LASTEXITCODE) {throw 'Création archive'}
Get-FileHash "$out.zip"
