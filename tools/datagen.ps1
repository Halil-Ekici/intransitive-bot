param([string]$Engine = "build\rps.exe", [string]$Weights = "", [int]$Procs = 8, [int]$Games = 1000, [int]$Nodes = 8000, [string]$Tag = "dg", [int]$Seed = 1000)
# Runs $Procs parallel self-play processes; output data\<Tag>_<i>.txt (fen;score;result)
Set-Location (Split-Path $PSScriptRoot -Parent)
$jobs = @()
for ($i = 1; $i -le $Procs; $i++) {
    $cmds = @()
    if ($Weights) { $cmds += "`"setoption name Weights value $Weights`"" }
    $cmds += "`"datagen $Games $Nodes data\$($Tag)_$i.txt $($Seed + $i * 7919)`""
    $jobs += Start-Process -FilePath $Engine -ArgumentList ($cmds -join " ") -NoNewWindow -PassThru -RedirectStandardOutput "data\$($Tag)_$i.log"
}
$jobs | Wait-Process
$total = 0
for ($i = 1; $i -le $Procs; $i++) { $total += (Get-Content "data\$($Tag)_$i.txt" | Measure-Object -Line).Lines }
"datagen $Tag done: $total positions"
