# Run GNU Make on Windows with the tools that tools\setup.ps1 installed.
# The PATH changes last for this process only. Arguments go to make as they are.
$ErrorActionPreference = 'Stop'
$oldPath = $env:Path
Push-Location -LiteralPath $PSScriptRoot
try {
    # The same place the Makefile looks: local.mk, then F5_TOOLS, then the default.
    $tools = $env:F5_TOOLS
    if (Test-Path local.mk) {
        $line = Get-Content local.mk | Where-Object { $_ -match '^\s*F5_TOOLS\s*[:?]?=\s*(\S+)' } |
            Select-Object -Last 1
        if ($line -match '=\s*(\S+)') { $tools = $Matches[1] }
    }
    if (-not $tools) { $tools = 'work\toolchain' }

    $paths = @((Join-Path $tools 'llvm-mingw\bin'))
    # The Makefile runs its commands in sh. Git for Windows has one.
    $git = Get-Command git.exe -ErrorAction SilentlyContinue
    if ($git) { $paths += Join-Path (Split-Path -Parent (Split-Path -Parent $git.Source)) 'usr\bin' }
    $paths = $paths | Where-Object { Test-Path -LiteralPath $_ } |
        ForEach-Object { (Resolve-Path -LiteralPath $_).Path }
    $env:Path = (@($paths) + $oldPath) -join ';'

    $make = Get-Command mingw32-make.exe, make.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $make) { throw 'GNU Make not found. Run tools\setup.ps1, or put make on PATH.' }
    if (-not (Get-Command sh.exe -ErrorAction SilentlyContinue)) {
        throw 'No sh.exe found. Install Git for Windows, or put a POSIX shell on PATH.'
    }
    & $make.Source @args
    $code = $LASTEXITCODE
} finally {
    $env:Path = $oldPath
    Pop-Location
}
exit $code
