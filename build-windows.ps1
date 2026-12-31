# Сборка Kolobeat для Windows. Инструменты лежат в $Dev (компилятор ставится отдельно: Visual Studio Build Tools).
param([string]$Target='Kolobeat',[string]$Dev="$env:USERPROFILE\kolobeat-dev",[string]$Config='Release')
$src="$Dev\src"; robocopy $PSScriptRoot $src /MIR /NJH /NJS /NDL /NFL /NP | Out-Null
$env:PATH="${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:PATH"; $vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object { if($_ -match '^([^=]+)=(.*)$'){ Set-Item "env:$($matches[1])" $matches[2] } }
$cmake=(Get-ChildItem "$Dev\cmake\*\bin\cmake.exe")[0].FullName; $env:PATH="$Dev\ninja;$env:PATH"
if(-not (Test-Path "$Dev\build\build.ninja")){ & $cmake -S $src -B "$Dev\build" -G Ninja "-DCMAKE_BUILD_TYPE=$Config" "-DKB_JUCE=$($Dev -replace '\\','/')/juce/JUCE"; if($LASTEXITCODE){ exit 1 } }
& $cmake --build "$Dev\build" --target $Target; exit $LASTEXITCODE