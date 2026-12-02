param([int]$StartRound = 5, [int]$Rounds = 6, [string]$Engine = "build\v11.exe", [int]$Procs = 9, [int]$Games = 1500, [int]$Nodes = 6000, [int]$MatchGames = 600, [int]$KeepRounds = 4)
# Unattended improvement loop: self-play with the current best weights -> retune -> 600-game match -> accept if better.
# State: weights\best.txt (current best), data\loop_log.txt (one line per round).
Set-Location (Split-Path $PSScriptRoot -Parent)
$log = "data\loop_log.txt"
if (-not (Test-Path weights\best.txt)) { Copy-Item weights\w_v7.txt weights\best.txt }
for ($r = $StartRound; $r -lt $StartRound + $Rounds; $r++) {
    $t0 = Get-Date
    $tag = "dg$r"
    & .\tools\datagen.ps1 -Engine $Engine -Weights weights\best.txt -Procs $Procs -Games $Games -Nodes $Nodes -Tag $tag -Seed ($r * 1000) | Out-Null
    Get-Content "data\$($tag)_[0-9].txt" | Set-Content "data\$($tag)_all.txt" -Encoding ascii
    & $Engine "extract data\$($tag)_all.txt data\feat_$tag.bin" | Out-Null
    # tune on the most recent rounds only (memory)
    $feats = @()
    for ($k = [Math]::Max(1, $r - $KeepRounds + 1); $k -le $r; $k++) { if (Test-Path "data\feat_dg$k.bin") { $feats += "data\feat_dg$k.bin" } }
    $cand = "weights\w_r$r.txt"
    py -3 tools\tune.py --data @feats --init weights\best.txt --out $cand --epochs 400 --K 400 --freeze=none --lr 2 | Out-Null
    $m = py -3 tools\match.py --e1 $Engine --o1 "Weights=$cand" --e2 $Engine --o2 "Weights=weights\best.txt" --games $MatchGames --movetime 50 --conc 10 --seed ($r * 13) --pgn "data\m_loop_r$r.txt" | Select-Object -Last 1
    $score = [double]([regex]::Match($m, 'score ([0-9.]+)').Groups[1].Value)
    $accepted = $score -gt 0.5
    if ($accepted) { Copy-Item weights\best.txt "weights\best_before_r$r.txt"; Copy-Item $cand weights\best.txt }
    $mins = [int]((Get-Date) - $t0).TotalMinutes
    "round $r | $m | accepted=$accepted | $mins min" | Add-Content $log
}
"loop finished" | Add-Content $log
