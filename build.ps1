param([string]$Out = "build\rps.exe", [string]$Extra = "")
Set-Location $PSScriptRoot
$src = Get-ChildItem src\*.cpp | ForEach-Object { $_.FullName }
$args2 = @("-O3", "-march=native", "-std=c++20", "-DNDEBUG", "-Wall") + $src + @("-o", $Out)
if ($Extra) { $args2 = $Extra.Split(" ") + $args2 }
$log = cmd /c "py -3 -m ziglang c++ $($args2 -join ' ') 2>&1"
$code = $LASTEXITCODE
$log | ForEach-Object { "$_" }
if ($code -ne 0) { throw "build failed" }
"built $Out"
