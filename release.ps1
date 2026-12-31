# Выпуск новой версии: .\release.ps1 -Version 2.2.0 -Notes "Что нового"
# Собирает Windows здесь, Mac на серверах GitHub, потом выкладывает оба файла. После этого программы у людей предложат обновиться.
param([Parameter(Mandatory)][string]$Version,[Parameter(Mandatory)][string]$Notes,[string]$Dev="$env:USERPROFILE\kolobeat-dev",[string]$Repo='lolcheltibottt-maker/misha-studio')
$env:PATH="C:\Program Files\Git\cmd;C:\Program Files\GitHub CLI;$env:PATH"; $u=New-Object Text.UTF8Encoding $false; $d="$Dev\repo"
$f="$PSScriptRoot\CMakeLists.txt"; [IO.File]::WriteAllText($f,([IO.File]::ReadAllText($f) -replace 'project\(Kolobeat VERSION [\d.]+',"project(Kolobeat VERSION $Version"),$u)
& "$PSScriptRoot\build-windows.ps1" | Select-Object -Last 1; if($LASTEXITCODE){ 'Сборка Windows не удалась'; exit 1 }
robocopy $PSScriptRoot $d /MIR /XD .git /NJH /NJS /NDL /NFL /NP | Out-Null
git -C $d add -A; [IO.File]::WriteAllText("$Dev\msg.txt","Misha Studio $Version`n`n$Notes`n`nCo-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`n",$u); git -C $d commit -q -F "$Dev\msg.txt"; git -C $d push -q origin main; if($LASTEXITCODE){ 'Код не загрузился'; exit 1 }
$sha=git -C $d rev-parse HEAD; $id=$null; for($i=0;$i -lt 20 -and -not $id;$i++){ Start-Sleep 3; $id=gh run list -R $Repo -w build.yml -c $sha --json databaseId --jq '.[0].databaseId' }
"сборка Mac $id"; gh run watch $id -R $Repo --interval 15 --exit-status | Out-Null; if($LASTEXITCODE){ 'Сборка Mac не удалась'; gh run view $id -R $Repo; exit 1 }
$o="$Dev\release-$Version"; if(Test-Path $o){ Remove-Item $o -Recurse -Force -Confirm:$false }; gh run download $id -R $Repo -n Misha-Studio-Mac -D $o
Copy-Item (Get-ChildItem "$Dev\build\Kolobeat_artefacts" -Recurse -Filter 'Misha Studio.exe')[0].FullName "$o\Misha-Studio-Windows.exe"
[IO.File]::WriteAllText("$Dev\notes.txt",$Notes,$u); gh release create "v$Version" "$o\Misha-Studio-Mac.dmg" "$o\Misha-Studio-Mac.zip" "$o\Misha-Studio-Windows.exe" -R $Repo --target $sha --title "Misha Studio $Version" --notes-file "$Dev\notes.txt"; if($LASTEXITCODE){ 'Выпуск не создался'; exit 1 }
Copy-Item "$o\Misha-Studio-Mac.dmg" "$PSScriptRoot\..\Misha Studio для Mac.dmg"; Copy-Item "$o\Misha-Studio-Windows.exe" "$PSScriptRoot\..\Misha Studio.exe"
"готово: $Version"
