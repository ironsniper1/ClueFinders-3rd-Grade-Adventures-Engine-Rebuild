# Runs Ghidra headless with its settings and cache kept in a local folder.
# Usage: .\ghidra-headless.ps1 <analyzeHeadless args...>
# Needs: GHIDRA_HOME (the Ghidra folder, e.g. ...\ghidra_12.2_PUBLIC) and a JDK (JAVA_HOME, or java on PATH).
# Optional: CF3_TOOLS, where Ghidra's config and cache go (default: ..\..\_tools next to this repo).
$t = if ($env:CF3_TOOLS) { $env:CF3_TOOLS } else { Join-Path $PSScriptRoot "..\..\_tools" }
if (-not $env:GHIDRA_HOME) { Write-Error "Set GHIDRA_HOME to your Ghidra folder"; exit 1 }
$env:XDG_CONFIG_HOME = "$t\ghidra-config"
$env:XDG_CACHE_HOME  = "$t\ghidra-cache"
if ($env:JAVA_HOME) { $env:PATH = "$env:JAVA_HOME\bin;$env:PATH" }
& "$env:GHIDRA_HOME\support\analyzeHeadless.bat" @args
exit $LASTEXITCODE