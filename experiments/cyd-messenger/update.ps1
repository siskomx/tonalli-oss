# Builds the firmware for each kind of board and signs it for an update over Wi-Fi. Uses g++ and pio from PATH, or -Compiler and -Pio.
# -Package also writes a ZIP for other people to install on the 4 inch board: both files, instructions and licenses.
# The first run makes your secret update key outside this repository. Keep a copy of it; never share or commit it.
param([string]$Compiler = 'g++', [string]$Pio = 'pio', [string]$Key = (Join-Path $HOME '.cyd-messenger/update.key'), [string]$Package)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$out = Join-Path $root '.pio/host-test'
New-Item -ItemType Directory -Force $out, (Split-Path $Key -Parent) | Out-Null
& $Compiler -x c -O1 -c "$root/lib/monocypher/monocypher.c" -o "$out/monocypher.o"
if ($LASTEXITCODE) { throw 'monocypher failed to compile' }
& $Compiler -std=c++17 -O1 "-I$root/lib/monocypher" "$root/tools/sign.cpp" "$out/monocypher.o" -static -o "$out/sign.exe"
if ($LASTEXITCODE) { throw 'the signing tool failed to compile' }
$header = Join-Path $root 'include/update_key.h'
$before = if (Test-Path $header) { Get-Content -Raw $header } else { '' }
& "$out/sign.exe" key $Key "$out/update_key.h"
if ($LASTEXITCODE) { throw 'no update key' }
if ($before -ne (Get-Content -Raw "$out/update_key.h")) { Copy-Item -Force "$out/update_key.h" $header }
& $Pio run -d $root
if ($LASTEXITCODE) { throw 'the firmware failed to build' }
$version = [regex]::Match((Get-Content -Raw "$root/src/firmware.h"), 'CYD_VERSION "([0-9.]+)"').Groups[1].Value
foreach ($board in 'cydc5', 'cyd40') {
    $signed = Join-Path $root ".pio/$($board.Replace('cyd40', 'cyd'))-$version.cydfw"
    & "$out/sign.exe" file $Key "$root/.pio/build/$board/firmware.bin" $signed
    if ($LASTEXITCODE) { throw 'signing failed' }
    Copy-Item -Force $signed $signed.Replace("-$version.", '-latest.')  # the same name every time, for a server
    Write-Host "Signed update for ${board}: $signed"
}
if ($Package) {
    $numbers = { param($file) [regex]::Match((Get-Content -Raw $file), '\{([0-9, ]+)\}').Groups[1].Value }
    if ((& $numbers $header) -ne (& $numbers "$root/include/release_key.h")) { throw 'This key is not the one in include/release_key.h: boards with released firmware would refuse the update.' }
    $name = 'Tonalli-ESP32-CYD-E32R40T'
    $stage = Join-Path $out $name
    if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
    New-Item -ItemType Directory -Force "$stage/licenses", $Package | Out-Null
    Copy-Item "$root/.pio/build/cyd40/install.bin" "$stage/first-install.bin"
    Copy-Item $signed "$stage/update.cydfw"
    (Get-Content -Raw -Encoding utf8 "$root/tools/INSTALL.txt").Replace('{version}', $version) | Set-Content -Encoding utf8 "$stage/README.txt"
    $licenses = [ordered]@{
        'Tonalli-GPL-3.0.txt' = "$root/../../LICENSE"; 'Monocypher.md' = "$root/lib/monocypher/LICENCE.md"
        'Montserrat-OFL.txt' = "$root/src/fonts/OFL-Montserrat.txt"; 'FontAwesome5.txt' = "$root/src/fonts/FontAwesome5.txt"
        'LVGL.txt' = "$root/.pio/libdeps/cyd40/lvgl/LICENCE.txt"; 'LovyanGFX.txt' = "$root/.pio/libdeps/cyd40/LovyanGFX/license.txt"
        'NimBLE-Arduino-Apache-2.0.txt' = "$root/.pio/libdeps/cyd40/NimBLE-Arduino/LICENSE"
        'Arduino-ESP32-LGPL-2.1.txt' = "$root/../../broker/licenses/linux-runtime/common-licenses/LGPL-2.1"
        'ESP-IDF-Apache-2.0.txt' = "$root/../../android/licenses/Apache-2.0.txt"
    }
    foreach ($file in $licenses.Keys) { Copy-Item $licenses[$file] "$stage/licenses/$file" }
    $zip = Join-Path $Package "$name.zip"
    if (Test-Path $zip) { Remove-Item $zip }
    & "$root/../../scripts/new-portable-zip.ps1" -Folder $stage -Zip $zip
    Write-Host "Package: $zip"
}
