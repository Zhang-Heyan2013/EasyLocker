$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent $repo
$gxx = if ($env:CXX) { $env:CXX } else { 'g++' }

$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ('easylocker-test-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tmp | Out-Null

function Assert($condition, $message) {
    if (-not $condition) { throw "Assertion failed: $message" }
}

$script:LastToolExitCode = 0

function Run-Tool($exe, $arguments) {
    $output = & $exe @arguments 2>&1 | Out-String
    $script:LastToolExitCode = $LASTEXITCODE
    if ($output) { Write-Information $output -InformationAction Continue }
    return $script:LastToolExitCode
}

try {
    Write-Output "Using compiler: $gxx"

    $randomKey = Join-Path $tmp 'randomkey.exe'
    $lock = Join-Path $tmp 'lock.exe'

    $randomBuildArgs = @('-std=c++17', '-Wall', '-Wextra', '-pedantic', (Join-Path $root 'RandomKey.cpp'), '-O2', '-o', $randomKey)
    if ($IsWindows -or $env:OS -eq 'Windows_NT') {
        $randomBuildArgs += '-lbcrypt'
    }
    & $gxx @randomBuildArgs
    Assert ($LASTEXITCODE -eq 0) 'RandomKey build'

    & $gxx -std=c++17 -Wall -Wextra -pedantic (Join-Path $root 'Lock.cpp') -O2 -o $lock
    Assert ($LASTEXITCODE -eq 0) 'Lock build'

    Assert ((Run-Tool $randomKey @('-v')) -eq 0) 'randomkey -v'
    Assert ((Run-Tool $randomKey @('-h')) -eq 0) 'randomkey -h'
    Assert ((Run-Tool $randomKey @('-v', '-s', '16')) -ne 0) 'randomkey reject -v with options'
    Assert ((Run-Tool $randomKey @('-h', '-f')) -ne 0) 'randomkey reject -h with options'
    Assert ((Run-Tool $randomKey @('-v', '-h')) -ne 0) 'randomkey reject -v with -h'
    Assert ((Run-Tool $lock @('-v')) -eq 0) 'lock -v'

    $key = Join-Path $tmp 'key.bin'
    Assert ((Run-Tool $randomKey @('-s', '16', '-o', $key, '-f')) -eq 0) 'generate key'
    Assert ((Get-Item $key).Length -eq 16) 'generated key size'

    $input = Join-Path $tmp 'input.txt'
    Set-Content -Path $input -Value 'EasyLocker roundtrip test' -NoNewline

    $enc = Join-Path $tmp 'enc.bin'
    $dec = Join-Path $tmp 'dec.txt'
    Assert ((Run-Tool $lock @('-k', $key, '-i', $input, '-o', $enc, '-f')) -eq 0) 'encrypt'
    Assert ((Run-Tool $lock @('-k', $key, '-i', $enc, '-o', $dec, '-f')) -eq 0) 'decrypt'

    $originalHash = (Get-FileHash $input -Algorithm SHA256).Hash
    $decodedHash = (Get-FileHash $dec -Algorithm SHA256).Hash
    Assert ($originalHash -eq $decodedHash) 'roundtrip hash'

    $badBlock = Join-Path $tmp 'bad-block.bin'
    Assert ((Run-Tool $lock @('-k', $key, '-i', $input, '-o', $badBlock, '-m', '0', '-f')) -ne 0) 'reject -m 0'
    Assert ((Run-Tool $lock @('-k', $key, '-i', $input, '-o', $badBlock, '-m', '65537', '-f')) -ne 0) 'reject excessive -m'

    $sameFile = Join-Path $tmp 'same.bin'
    Copy-Item $input $sameFile
    Assert ((Run-Tool $lock @('-k', $key, '-i', $sameFile, '-o', $sameFile, '-f')) -ne 0) 'reject same input/output path'
    Assert ((Get-FileHash $sameFile -Algorithm SHA256).Hash -eq $originalHash) 'same file preserved'

    Write-Output 'All tests passed.'
} finally {
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
}