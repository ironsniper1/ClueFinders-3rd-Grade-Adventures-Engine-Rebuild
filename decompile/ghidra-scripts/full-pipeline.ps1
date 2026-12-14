# Full decompile pipeline for one binary.
# Usage: .\full-pipeline.ps1 <file name in bin>   e.g. Smackw32.dll
#        .\full-pipeline.ps1 X.DLL -Bin <dir> -ProjectDir <dir> -Project <name> -Out <dir>   (another game / project)
param(
  [Parameter(Mandatory)] [string]$Name,
  [string]$Bin = (Join-Path (Split-Path $PSScriptRoot) "bin"),         # copies of the game's binaries (not in this repo)
  [string]$ProjectDir = (Join-Path (Split-Path $PSScriptRoot) "project"),
  [string]$Project = "CF3",
  [string]$Out
)
$w = Split-Path $PSScriptRoot
$run = "$PSScriptRoot\ghidra-headless.ps1"
if (-not $Out) { $Out = "$w\output" }
$out = Join-Path $Out $Name
New-Item -ItemType Directory -Force "$out\pass1", $ProjectDir | Out-Null

# 1. import + Ghidra's own analysis, export the first-pass result
& $run $ProjectDir $Project -import (Join-Path $Bin $Name) -overwrite -scriptPath "$PSScriptRoot" `
    -postScript ExportDecomp.java "$out\pass1" 2>$null | Where-Object { $_ -cmatch 'DONE|^ERROR|error:' }

# 2. recovery, junk removal, cleanup, coverage, final export
& $run $ProjectDir $Project -process $Name -noanalysis -scriptPath "$PSScriptRoot" `
    -postScript Coverage.java "$out\pass1" `
    -postScript Recover2.java -postScript Recover3.java -postScript Recover4.java -postScript Recover3.java `
    -postScript Audit.java "$out" "$out\pass1\$Name.functions.txt" remove `
    -postScript Recover3.java -postScript Realign.java "$out\pass1\$Name.functions.txt" -postScript FixFillers.java `
    -postScript Finish.java -postScript Coverage.java "$out" -postScript ExportDecomp.java "$out" 2>$null |
    Where-Object { $_ -cmatch 'RECOVER|AUDIT|REALIGN|FIXFILLERS|FINISH|BLOCK|DONE|^ERROR|error:' }
