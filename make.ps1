# Use the existing local compilers and Git's POSIX shell for this process only.
$ErrorActionPreference = 'Stop'
$oldPath = $env:Path
Push-Location -LiteralPath $PSScriptRoot
try {
    $tc = if ($env:F5_BIN) { $env:F5_BIN } else { '..\toolchain\tc32\bin' }
    $mingw = Get-ChildItem -Directory '..\..\sdl-test\tools\llvm-mingw-*\bin' -ErrorAction SilentlyContinue |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'mingw32-make.exe') } |
        Sort-Object FullName -Descending | Select-Object -First 1
    $paths = @((Resolve-Path -LiteralPath $tc).Path, $mingw.FullName, "$env:ProgramFiles\Git\usr\bin")
    $env:Path = (@($paths | Where-Object { $_ -and (Test-Path -LiteralPath $_) }) + $oldPath) -join ';'
    & mingw32-make.exe HOSTCC=clang @args
    $code = $LASTEXITCODE
} finally {
    $env:Path = $oldPath
    Pop-Location
}
exit $code
