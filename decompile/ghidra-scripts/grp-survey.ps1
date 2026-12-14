# Checks the RGrp layout against every .grp file and counts resource types.
# Layout (big-endian): "RGrp" u32 0 | u32 count | u32 dirOffset
#   dir entry (16 bytes): char[4] type | u32 id | u32 size | u32 offset
param([Parameter(Mandatory)] [string]$Assets)   # the game's Assets folder
function U32([byte[]]$b, [int]$o) { return ([uint32]$b[$o] -shl 24) -bor ([uint32]$b[$o+1] -shl 16) -bor ([uint32]$b[$o+2] -shl 8) -bor [uint32]$b[$o+3] }
$types = @{}; $bad = @()
foreach ($f in Get-ChildItem $Assets -Filter *.grp) {
    $b = [IO.File]::ReadAllBytes($f.FullName)
    if ([Text.Encoding]::ASCII.GetString($b, 0, 4) -ne 'RGrp') { $bad += "$($f.Name): no RGrp magic"; continue }
    $n = U32 $b 8; $dir = U32 $b 12
    if ($dir + 16 * $n -ne $b.Length) { $bad += "$($f.Name): dir $dir + 16*$n != size $($b.Length)" }
    for ($i = 0; $i -lt $n; $i++) {
        $e = $dir + 16 * $i
        $t = [Text.Encoding]::ASCII.GetString($b, $e, 4); $sz = U32 $b ($e + 8); $off = U32 $b ($e + 12)
        if ($off + $sz -gt $dir) { $bad += "$($f.Name): entry $i ($t) runs past directory" }
        if (-not $types[$t]) { $types[$t] = [pscustomobject]@{ Type = $t; Count = 0; Bytes = 0L; Files = 0; Example = "$($f.Name)#$(U32 $b ($e+4))" ; Head = [BitConverter]::ToString($b, $off, [Math]::Min(16, $sz)) } }
        $types[$t].Count++; $types[$t].Bytes += $sz
    }
}
"files with problems: $($bad.Count)"; $bad | Select-Object -First 10
$types.Values | Sort-Object Bytes -Descending | Format-Table Type, Count, @{n='MB';e={[Math]::Round($_.Bytes/1MB,1)}}, Example, Head -AutoSize | Out-String -Width 250
