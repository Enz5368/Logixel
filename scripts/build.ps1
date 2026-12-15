param([ValidateSet('Debug','Release')]$Config='Release',[switch]$Dev)
$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$qt=(Resolve-Path .deps/qt/6.8.3/mingw_64).Path
$sdk=(Resolve-Path .deps/mlt-sdk).Path
$compiler=(Resolve-Path .deps/qt/Tools/mingw1310_64/bin).Path
Remove-Item Env:GCC_EXEC_PREFIX,Env:LIBRARY_PATH -ErrorAction SilentlyContinue
$env:Path="$compiler;$qt/bin;"+$env:Path
$tree=if ($Dev) {"build/dev/$Config"} else {"build/qtkit/$Config"}
cmake -S . -B $tree -G Ninja "-DCMAKE_CXX_COMPILER=$compiler/g++.exe" "-DCMAKE_PREFIX_PATH=$qt;$sdk" "-DCMAKE_BUILD_TYPE=$Config" "-DLOGIXEL_UI_TESTS=$($Dev.IsPresent)" -DCMAKE_CXX_SCAN_FOR_MODULES=OFF
if($LASTEXITCODE){throw 'Configuration Logixel'}
cmake --build $tree --parallel 4
if($LASTEXITCODE){throw 'Compilation Logixel'}
