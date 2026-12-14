param([Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference='Stop'
$package=(Resolve-Path -LiteralPath $Directory).Path
$scratch=Join-Path ([System.IO.Path]::GetTempPath()) ("Logixel recette "+[Guid]::NewGuid().ToString('N'))
New-Item $scratch -ItemType Directory | Out-Null
$clip=Join-Path $scratch 'Plan vertical.mov'
$movie=Join-Path $scratch 'Coupe finale.mp4'
$ff=Join-Path $package 'ffmpeg.exe'
$probe=Join-Path $package 'ffprobe.exe'
$env:Path="$env:SystemRoot\System32;$env:SystemRoot"
$env:QT_PLUGIN_PATH=''
$env:QT_FORCE_STDERR_LOGGING='1'
$env:QML_IMPORT_PATH=''
& $ff -nostdin -v error -f lavfi -i 'testsrc2=s=180x320:r=30:d=6' -f lavfi -i 'aevalsrc=if(between(t\,2.5\,2.7)+between(t\,4.5\,4.7)\,0.5*sin(2*PI*440*t)\,0):s=48000:d=6' -c:v libopenh264 -b:v 1M -c:a aac -shortest $clip
if($LASTEXITCODE){throw 'Génération du MOV'}
$preview=Join-Path $scratch 'Moniteur.png'
$window=Start-Process -FilePath "$package/Logixel.exe" -ArgumentList @('--test-window',('"'+$preview+'"'),('"'+$clip+'"')) -WorkingDirectory $scratch -WindowStyle Hidden -PassThru -Wait -RedirectStandardError "$scratch/preview.log"
if($window.ExitCode -ne 0 -or !(Test-Path -LiteralPath $preview)){Get-Content "$scratch/preview.log"; throw "Lecture impossible : $scratch"}
$app=Start-Process -FilePath "$package/Logixel.exe" -ArgumentList @('--test-segment',('"'+$clip+'"'),('"'+$movie+'"')) -WorkingDirectory $scratch -WindowStyle Hidden -PassThru -RedirectStandardError "$scratch/diagnostic.txt"
$null=$app.Handle
if(!$app.WaitForExit(90000)){$app.Kill(); throw "Délai dépassé, voir $scratch"}
if($app.ExitCode -ne 0){Get-Content "$scratch/diagnostic.txt"; throw "Logixel code $($app.ExitCode), voir $scratch"}
$meta=(& $probe -v error -show_streams -of json $movie | Out-String | ConvertFrom-Json)
$video=$meta.streams | Where-Object codec_type -eq video
$audio=$meta.streams | Where-Object codec_type -eq audio
if($video.codec_name -ne 'h264' -or $video.nb_frames -ne '90' -or $video.width -ne 1080 -or $video.height -ne 1920 -or $audio.codec_name -ne 'aac'){throw "Format inattendu : $scratch"}
& $ff -v error -xerror -i $movie -f null -
if($LASTEXITCODE){throw "Relecture impossible : $scratch"}
foreach($point in @(@(0,'first'),@(89,'last'))){
    $metric=Join-Path $scratch ("image-"+$point[1]+".log")
    $png=$movie+'.'+$point[1]+'.png'
    $filter="select=eq(n\,$($point[0])),setpts=PTS-STARTPTS,scale=180:320,format=rgb24[v];[1:v]format=rgb24[r];[v][r]psnr"
    $check=Start-Process -FilePath $ff -ArgumentList @('-hide_banner','-nostats','-i',('"'+$movie+'"'),'-i',('"'+$png+'"'),'-filter_complex',('"'+$filter+'"'),'-frames:v','1','-an','-f','null','-') -WindowStyle Hidden -Wait -PassThru -RedirectStandardError $metric
    $match=[regex]::Match((Get-Content $metric -Raw),'average:(inf|[0-9.]+)')
    if($check.ExitCode -or !$match.Success){throw "Comparaison image impossible : $metric"}
    if($match.Groups[1].Value -ne 'inf' -and [double]::Parse($match.Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture) -lt 24){throw "Image exportée différente du moniteur : $metric"}
}
$soundLog=Join-Path $scratch 'audio.log'
$measure=Start-Process -FilePath $ff -ArgumentList @('-hide_banner','-nostats','-i',('"'+$movie+'"'),'-af','silencedetect=n=-35dB:d=0.1','-vn','-f','null','-') -WindowStyle Hidden -Wait -PassThru -RedirectStandardError $soundLog
if($measure.ExitCode){throw 'Analyse audio impossible'}
$log=Get-Content $soundLog -Raw
$edges=[regex]::Matches($log,'silence_end: ([0-9.]+)')
if($edges.Count -lt 2){throw 'Impulsions audio manquantes'}
foreach($i in 0,1){
    $seconds=[double]::Parse($edges[$i].Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)
    if([math]::Abs($seconds-(0.5+2*$i)) -gt (1/30)){throw 'Décalage audio supérieur à une image'}
}
Write-Output "PASS | MOV -> MP4, 90 images, 1080x1920, H.264 + AAC, deux impulsions synchronisées | $movie"
