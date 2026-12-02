param([string]$Weights = "", [string]$Out = "build\rps.wasm", [string]$Opt = "-O3")
Set-Location (Split-Path $PSScriptRoot -Parent)
$defs = @()
if ($Weights) {
    $w = (Get-Content $Weights -Raw).Split(@(" ", "`n", "`r", "`t"), [StringSplitOptions]::RemoveEmptyEntries)
    "static const int EMBEDDED_W[] = {" + ($w -join ",") + "};" | Set-Content wasm\weights_embed.h -Encoding ascii
    $defs += "-DEMBED_WEIGHTS"
}
$src = @("src\board.cpp", "src\eval.cpp", "src\search.cpp", "wasm\wasm_api.cpp", "wasm\nnue_stub.cpp")
$cmd = "py -3 -m ziglang c++ -target wasm32-wasi $Opt -s -fno-exceptions -mexec-model=reactor -std=c++20 -DNDEBUG -DNO_THREADS -DNO_FILES $($defs -join ' ') $($src -join ' ') -o $Out -Wl,--export=malloc 2>&1"
$log = cmd /c $cmd
$code = $LASTEXITCODE
$log | ForEach-Object { "$_" }
if ($code -ne 0) { throw "wasm build failed" }
$bytes = [IO.File]::ReadAllBytes((Resolve-Path $Out))
"built $Out ($($bytes.Length) bytes)"
[Convert]::ToBase64String($bytes) | Set-Content "$Out.b64" -Encoding ascii -NoNewline
