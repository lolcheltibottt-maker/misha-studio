# Запускает задание GitHub сразу на нескольких видах Mac и возвращает номер первого успешного. Остальные отменяет.
param([string]$Workflow,[string]$Repo='lolcheltibottt-maker/misha-studio',[string[]]$Pools=@('macos-15','macos-15-intel','macos-14'),[int]$Minutes=60)
$from=(Get-Date).ToUniversalTime().AddSeconds(-20); foreach($p in $Pools){ gh workflow run $Workflow -R $Repo -f runner=$p | Out-Null }
Start-Sleep 8; $end=(Get-Date).AddMinutes($Minutes)
while((Get-Date) -lt $end){
  $r=@(gh run list -R $Repo -w $Workflow -L 10 --json databaseId,status,conclusion,createdAt,displayTitle | ConvertFrom-Json | ForEach-Object { $_ } | Where-Object { ([datetime]$_.createdAt).ToUniversalTime() -ge $from })
  $ok=@($r | Where-Object { $_.conclusion -eq 'success' })
  if($ok.Count){ foreach($x in $r){ if($x.status -ne 'completed'){ gh run cancel $x.databaseId -R $Repo | Out-Null } }; Write-Host "успех: $($ok[0].displayTitle)"; return $ok[0].databaseId }
  if($r.Count -ge $Pools.Count -and -not @($r | Where-Object { $_.status -ne 'completed' }).Count){ foreach($x in $r){ Write-Host "$($x.displayTitle): $($x.conclusion) $($x.databaseId)" }; return }
  Start-Sleep 12
}
Write-Host 'время вышло'