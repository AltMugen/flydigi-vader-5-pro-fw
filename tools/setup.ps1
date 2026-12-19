# Install the Telink SDK, the TC32 compiler and LLVM-MinGW (GNU Make, a host C
# compiler, clang-tidy) for Windows x86-64 at the versions in
# tools\toolchain.env. They go to work\toolchain, or to F5_TOOLS if set.
# Whatever is already there is kept, so the script can be run again.
# Git for Windows supplies the POSIX shell the Makefile needs.
param(
    # Skip LLVM-MinGW when make and a C compiler are already on PATH.
    [switch]$NoHostTools
)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)

$pin = @{}
Get-Content tools\toolchain.env | Where-Object { $_ -match '^(\w+)=(.*)$' } |
    ForEach-Object { $pin[$Matches[1]] = $Matches[2] }

$tools = if ($env:F5_TOOLS) { $env:F5_TOOLS } else { 'work\toolchain' }
New-Item -ItemType Directory -Force $tools | Out-Null
$tools = (Resolve-Path -LiteralPath $tools).Path
$tmp = Join-Path $tools ('download.' + [IO.Path]::GetRandomFileName())
New-Item -ItemType Directory $tmp | Out-Null
# Git's tar reads the colon in D:\ as a remote host. The one in Windows does not.
$tar = Join-Path $env:SystemRoot 'System32\tar.exe'

function Get-Download($url, $file, $sha256) {
    if (-not $sha256) { throw "No SHA-256 pinned for $url in tools\toolchain.env" }
    & curl.exe -fL $url -o $file
    if ($LASTEXITCODE) { throw "Download failed: $url" }
    $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash
    if ($actual -ne $sha256) { throw "SHA-256 of $url is $actual, expected $sha256" }
}

function Expand-Tar($file, $folder, [string[]]$options) {
    New-Item -ItemType Directory $folder | Out-Null
    & $tar -xf $file -C $folder @options
    if ($LASTEXITCODE) { throw "Could not unpack $file" }
}

try {
    $sdk = Join-Path $tools "sdk\$($pin.F5_SDK_VERSION)"
    if (Test-Path -LiteralPath $sdk) {
        Write-Host "SDK $($pin.F5_SDK_VERSION): already in $sdk"
    } else {
        Write-Host "SDK $($pin.F5_SDK_VERSION): downloading"
        $file = Join-Path $tmp 'sdk.tar.gz'
        & curl.exe -fL "https://codeload.github.com/telink-semi/tc_platform_sdk/tar.gz/$($pin.F5_SDK_REV)" -o $file
        if ($LASTEXITCODE) { throw 'Download of the SDK failed' }
        Expand-Tar $file "$tmp\sdk" '--strip-components=1'
        $lib = (Get-FileHash -Algorithm SHA256 "$tmp\sdk\chip\B80\drivers\lib\libdriver_b80.a").Hash
        if ($lib -ne $pin.F5_SDK_LIB_SHA256) { throw "libdriver_b80.a is not the one of SDK $($pin.F5_SDK_VERSION)" }
        # The controller and the receiver carry the flash package of the B80.
        # Latin-1 keeps every byte of the file as it is.
        $header = "$tmp\sdk\demo\vendor\common\B80\calibration\calibration.h"
        $latin1 = [Text.Encoding]::GetEncoding(28591)
        $text = [IO.File]::ReadAllText($header, $latin1)
        $text = [regex]::Replace($text, '(?m)^(#define PACKAGE_TYPE\s+)OTP_PACKAGE', '${1}FLASH_PACKAGE')
        [IO.File]::WriteAllText($header, $text, $latin1)
        New-Item -ItemType Directory -Force (Split-Path -Parent $sdk) | Out-Null
        Move-Item -LiteralPath "$tmp\sdk" -Destination $sdk
    }

    if (Test-Path -LiteralPath "$tools\tc32\bin\tc32-elf-gcc.exe") {
        Write-Host "TC32 compiler: already in $tools\tc32"
    } else {
        Write-Host 'TC32 compiler: downloading'
        $file = Join-Path $tmp 'tc32.tar.xz'
        Get-Download $pin.F5_TC32_WINDOWS_URL $file $pin.F5_TC32_WINDOWS_SHA256
        Expand-Tar $file "$tmp\tc32"
        $gcc = Get-ChildItem -Recurse -Filter tc32-elf-gcc.exe "$tmp\tc32" | Select-Object -First 1
        if (-not $gcc) { throw 'The archive holds no tc32-elf-gcc.exe' }
        if (Test-Path -LiteralPath "$tools\tc32") { Remove-Item -Recurse -Force -LiteralPath "$tools\tc32" }
        Move-Item -LiteralPath $gcc.Directory.Parent.FullName -Destination "$tools\tc32"
    }

    if ($NoHostTools) {
        Write-Host 'LLVM-MinGW: skipped'
    } elseif (Test-Path -LiteralPath "$tools\llvm-mingw\bin\mingw32-make.exe") {
        Write-Host "LLVM-MinGW: already in $tools\llvm-mingw"
    } else {
        Write-Host "LLVM-MinGW $($pin.F5_MINGW_VERSION): downloading"
        $name = "llvm-mingw-$($pin.F5_MINGW_VERSION)-ucrt-x86_64"
        $file = Join-Path $tmp 'llvm-mingw.zip'
        Get-Download "https://github.com/mstorsjo/llvm-mingw/releases/download/$($pin.F5_MINGW_VERSION)/$name.zip" $file $pin.F5_MINGW_SHA256
        Expand-Tar $file "$tmp\llvm-mingw"
        if (Test-Path -LiteralPath "$tools\llvm-mingw") { Remove-Item -Recurse -Force -LiteralPath "$tools\llvm-mingw" }
        Move-Item -LiteralPath "$tmp\llvm-mingw\$name" -Destination "$tools\llvm-mingw"
    }
} finally {
    Remove-Item -Recurse -Force -LiteralPath $tmp
}

Write-Host ''
if ($env:F5_TOOLS) {
    Write-Host 'Add this line to local.mk so that make finds the tools:'
    Write-Host "F5_TOOLS := $($tools -replace '\\', '/')"
}
Write-Host 'Next: .\make.ps1 doctor, then .\make.ps1 -j4 both'
