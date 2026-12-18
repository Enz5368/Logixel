param([Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference='Stop'
$pkg=(Resolve-Path $Directory).Path
$scratch=Join-Path $env:TEMP ("Logixel-ui-"+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($scratch)
Write-Output $scratch
# Keep the release and test executables separate.
$test="$pkg/Logixel-tests.exe"
Copy-Item "$PSScriptRoot/../build/dev/Release/Logixel.exe" $test
Copy-Item C:/msys64/ucrt64/bin/Qt6Test.dll $pkg
Copy-Item C:/msys64/ucrt64/share/qt6/plugins/platforms/qoffscreen.dll "$pkg/plugins/platforms"
$env:QT_QPA_PLATFORM='offscreen'
$env:QT_QUICK_BACKEND='software'
$env:QT_FORCE_STDERR_LOGGING='1'
$env:Path="$env:SystemRoot\system32;$env:SystemRoot"
$clip="$scratch\extrait.mov"
& "$pkg\ffmpeg.exe" -nostdin -v error -f lavfi -i testsrc2=s=640x360:r=30:d=4 -f lavfi -i sine=f=523:r=48000:d=4 -c:v libopenh264 -b:v 2M -c:a aac $clip
if ($LASTEXITCODE) {throw 'Création média'}
& "$pkg\ffmpeg.exe" -nostdin -v error -i $clip -an -c:v copy "$scratch\second.mov"
if ($LASTEXITCODE) {throw 'Création vidéo sans audio'}
$failures=@()
foreach ($case in 'relink','sounds','library-drop','linked-audio','interactions') {
    $params=switch($case) {
        'relink' { @($clip) }
        'sounds' { @("$scratch\sounds.png","$scratch\sounds.mp4") }
        'interactions' { @("$scratch\ui.png",$clip,"$scratch\second.mov") }
        default { @($clip,"$scratch\$case.mp4") }
    }
    $arguments=@("--test-$case")+@($params | ForEach-Object {'"'+$_+'"'})
    $proc=Start-Process -FilePath $test -ArgumentList $arguments -WorkingDirectory $scratch -WindowStyle Hidden -PassThru -RedirectStandardError "$scratch\$case.log"
    $null=$proc.Handle
    if (!$proc.WaitForExit(90000)) {throw "Délai : $case"}
    Write-Output "$case : $($proc.ExitCode)"
    if ($proc.ExitCode) {$failures+=$case;Get-Content "$scratch\$case.log" -Tail 6}
}
if ($failures.Count) {throw "Échecs : $failures"}
