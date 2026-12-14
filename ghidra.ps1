param([switch]$CompileOnly)
$ErrorActionPreference='Stop'
$BaseDir=Split-Path -Parent $PSScriptRoot
$D=Join-Path $BaseDir 'decompiler'
$Dist=Join-Path $D 'ghidra_12.2_PUBLIC'
$J=Join-Path $D 'jdk-25.0.5.1+2'
$LangSrc=Join-Path $BaseDir 'Ghidra_TELink_TC32\Telink_TC32'
$Install=Join-Path $Dist 'Ghidra\Processors\Telink_TC32'
$Language=Join-Path $Install 'data\languages'
$Scratch=Join-Path $D 'local'
$ProjectDir=Join-Path $D 'projects'
$Scripts=Join-Path $PSScriptRoot 'ghidra_scripts'
$Report=Join-Path $PSScriptRoot 'out\ghidra'
foreach ($dname in @($Scratch,$ProjectDir,$Install,$Language,$Report,$Scripts)) {
    if(!(Test-Path -LiteralPath $dname)){New-Item -ItemType Directory -Path $dname|Out-Null}
}
# Run in a child PowerShell process. Do not set a persistent Java location.
$env:JAVA_HOME=$J
$env:Path="$J\bin;$env:Path"
$env:APPDATA=$env:LOCALAPPDATA=$env:USERPROFILE=$env:TEMP=$env:TMP=$Scratch
$vm=@("-Duser.home=$Scratch","-Djava.io.tmpdir=$Scratch","-Djava.util.prefs.userRoot=$Scratch",'-Djava.awt.headless=true','-Xmx2G')
foreach($ln in Get-Content -LiteralPath "$Dist\support\launch.properties"){
    if($ln -match '^VMARGS(?:_WINDOWS)?=(.+)$'){ $vm+=$Matches[1].Trim() }
}
$vm+=@('-cp',"$Dist\Ghidra\Framework\Utility\lib\Utility.jar",'ghidra.Ghidra')
function Invoke-GhidraJava {
    & "$J\bin\java.exe" @vm @args
    if ($LASTEXITCODE) {throw "Java exit $LASTEXITCODE"}
}
# Only data files from the processor specification are used. No project build scripts.
Copy-Item -LiteralPath "$LangSrc\Module.manifest" -Destination $Install
foreach($ext in 'cspec','ldefs','slaspec') {
    Copy-Item -LiteralPath "$LangSrc\data\languages\Telink_TC32.$ext" -Destination $Language
}
$sp="$Language\Telink_TC32.slaspec"
$src=Get-Content -LiteralPath $sp -Raw
$src=$src.Replace('target:4 = inst_next + (displacement_0_11 << 12) + 2 * long_disp_0_11;','').Replace('call [target];','call tj_disp;')
$src=$src.Replace(':tjl tj_disp is op_11_5=0x0012 & displacement_0_11; long_disp_0_11 [ tj_disp = inst_next + (displacement_0_11 << 12) + 2 * long_disp_0_11; ]', 'Call22: reloc is op_11_5=0x0012 & displacement_0_11; long_disp_0_11 [ reloc = inst_next + (displacement_0_11 << 12) + 2 * long_disp_0_11; ] { export *:4 reloc; }' + [Environment]::NewLine + ':tjl Call22 is Call22').Replace('call tj_disp;', 'call Call22;')
$src=$src.Replace('reg_8_3 = pc + 4 + imm_0_8_x4;', 'reg_8_3 = ((inst_start + 4) & 0xfffffffc) + imm_0_8_x4;')
# TC32 NEG is arithmetic negation. Only MVN is complement.
$src=$src -replace '(?s)(:tnegs [^{]+\{\s*)reg_0_3 = ~reg_3_3;', '$1th_subflags0(reg_3_3); reg_0_3 = -reg_3_3;'
# In tstorem the lowest register goes to the lowest address. Build each
# higher-register child after the current store, not before it.
$storePattern='(?m)^(write_list_inc(?:[2-7]|_base):[^\r\n]*?\bis\b[^\r\n]*?& (write_list_inc[1-7])\s+& r[0-6][^\r\n]*?\{\s*\* mult_addr=[^\r\n}]+)\}'
if ([regex]::Matches($src,$storePattern).Count -ne 14) {throw 'Unexpected TC32 store register list'}
$src=$src -replace $storePattern,'$1 build $2; }'
Set-Content -LiteralPath $sp -Encoding utf8NoBOM -Value $src
# The upstream default peripheral ranges are for a different address space.
Set-Content -LiteralPath "$Language\Telink_TC32.pspec" -Encoding utf8NoBOM -Value '<processor_spec><programcounter register="pc"/></processor_spec>'
Invoke-GhidraJava ghidra.pcodeCPort.slgh_compile.SleighCompileLauncher $sp "$Language\Telink_TC32.sla"
if ($CompileOnly) {exit 0}
$srcImage=Join-Path $BaseDir 'OTA_F5_8208_V1048_1130.bin'
if ((Get-FileHash -LiteralPath $srcImage).Hash -ne 'b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec'){throw 'Incorrect reference image'}
if (!(Test-Path -LiteralPath "$PSScriptRoot\out\controller\symbols.txt")) {throw 'Run .\make.ps1 exact first'}
$startTime=[DateTime]::UtcNow
$project='f5_'+[guid]::NewGuid().ToString("N")
Invoke-GhidraJava ghidra.app.util.headless.AnalyzeHeadless $ProjectDir $project -import $srcImage -loader BinaryLoader -processor 'Telink_TC32:LE:16:default' -cspec default -noanalysis -scriptPath $Scripts -postScript DumpF5.java $Report -deleteProject
$index=Get-Item -LiteralPath "$Report\index.tsv"
if ($index.LastWriteTimeUtc -lt $startTime) {throw 'No fresh decompiler index'}
$rows=Import-Csv -LiteralPath $index.FullName -Delimiter "`t"
if (!$rows.Count) {throw 'Empty decompiler index'}
foreach ($row in $rows) {
    if ($row.status -notin @('generated','review')) {throw "Decompilation failed at $($row.address)"}
    $file=Get-Item -LiteralPath "$Report\$($row.address).c.txt"
    if ($file.LastWriteTimeUtc -lt $startTime -or !$file.Length) {throw "Stale output for $($row.function)"}
}
Write-Output "Verified $($rows.Count) fresh pseudocode files."

