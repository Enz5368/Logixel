param([Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference='Stop'
$pkg=(Resolve-Path $Directory).Path
$scratch=Join-Path $env:TEMP ("Logixel-essai-"+[Guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($scratch)
Write-Output $scratch
$env:Path="$env:SystemRoot\System32;$env:SystemRoot"
$env:QT_FORCE_STDERR_LOGGING='1'
$env:QT_PLUGIN_PATH=''
$env:QML_IMPORT_PATH=''
$clip="$scratch\extrait.mov"
& "$pkg\ffmpeg.exe" -nostdin -v error -f lavfi -i testsrc2=s=640x360:r=30:d=4 -f lavfi -i sine=f=523:r=48000:d=4 -c:v libopenh264 -b:v 2M -c:a aac $clip
if ($LASTEXITCODE) {throw 'Création média'}
$proc=Start-Process -FilePath "$pkg\Logixel.exe" -WorkingDirectory $scratch -WindowStyle Hidden -PassThru -ArgumentList '--test-workspace',('"'+$clip+'"'),('"'+$scratch+'"') -RedirectStandardError "$scratch\test.log"
$null=$proc.Handle
if (!$proc.WaitForExit(90000)) {$proc.Kill();throw 'Délai dépassé'}
Get-Content "$scratch\test.log"
if ($proc.ExitCode -ne 0) {throw "Échec : $($proc.ExitCode)"}
& "$pkg\ffmpeg.exe" -v error -xerror -i "$scratch\mix.wav" -f null -
if ($LASTEXITCODE) {throw 'Mixage illisible'}
$stream=(& "$pkg\ffprobe.exe" -v error -show_streams -of json "$scratch\mix.wav" | Out-String | ConvertFrom-Json).streams[0]
if ($stream.sample_rate -ne 48000 -or $stream.channels -ne 2) {throw 'Audio non conforme'}
$frames = foreach ($video in 'proxy.mp4','original.mp4') {
    & "$pkg\ffmpeg.exe" -v error -xerror -i "$scratch\$video" -map 0:v:0 -f hash -hash sha256 -
    if ($LASTEXITCODE) {throw "Décodage impossible : $video"}
}
if ($frames.Count -ne 2 -or $frames[0] -ne $frames[1]) {throw "Le proxy a modifié les images exportées"}
Write-Output "Export original et avec proxy : $($frames[0])"
Write-Output 'PASS | Proxy, montage, marqueur, verrou, historique, récupération, ancien projet, extrait et WAV'
