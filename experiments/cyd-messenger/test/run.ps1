# Builds and runs the protocol checks on this PC. Uses g++ from PATH, or -Compiler.
param([string]$Compiler = 'g++')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root '.pio/host-test'
New-Item -ItemType Directory -Force $out | Out-Null
& $Compiler -x c -O1 -c "$root/lib/monocypher/monocypher.c" -o "$out/monocypher.o"
if ($LASTEXITCODE) { throw 'monocypher failed to compile' }
& $Compiler -std=c++17 -O1 -Wall -Wextra "-I$root/lib/monocypher" "$PSScriptRoot/test_protocol.cpp" "$out/monocypher.o" -static -o "$out/test.exe"
if ($LASTEXITCODE) { throw 'test failed to compile' }
& "$out/test.exe"
exit $LASTEXITCODE
