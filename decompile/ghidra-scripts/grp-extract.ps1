# Unpacks ClueFinders .grp (RGrp) archives, including groups nested inside groups.
#   RGrp layout (big-endian): "RGrp" u32 0 | u32 count | u32 dirOffset
#   dir entry (16 bytes): char[4] type | u32 id | u32 size | u32 offset
# Output: <Out>\<grp name>\<TYPE>\<id>.<ext>; nested groups become folders <TYPE>\<id>\...
#   WAVE -> .wav (already RIFF), text types (M2DS K1DS ScIx) -> .txt, RRGB -> .rrgb,
#   ASEQ -> .aseq, LIPS/LIP3 -> .lips/.lip3, MPS -> .mpsc (compiled script), others -> .bin
# Also writes index.csv listing every resource.
param(
    [Parameter(Mandatory)] [string]$Assets,        # the game's Assets folder
    [string]$Out = ".\_extracted"
)
$ErrorActionPreference = 'Stop'
$ext = @{ WAVE = 'wav'; M2DS = 'txt'; K1DS = 'txt'; ScIx = 'txt'; RRGB = 'rrgb'; ASEQ = 'aseq'; LIPS = 'lips'; LIP3 = 'lip3'; MPS = 'mpsc' }
$index = New-Object System.Collections.Generic.List[string]
$index.Add('grp,path,type,id,size')

function U32([byte[]]$b, [long]$o) { return ([uint32]$b[$o] -shl 24) -bor ([uint32]$b[$o+1] -shl 16) -bor ([uint32]$b[$o+2] -shl 8) -bor [uint32]$b[$o+3] }

function Expand-Grp([byte[]]$b, [long]$base, [long]$len, [string]$dest, [string]$grpName) {
    if ([Text.Encoding]::ASCII.GetString($b, $base, 4) -ne 'RGrp') { throw "not an RGrp at $base in $grpName" }
    $n = U32 $b ($base + 8); $dir = U32 $b ($base + 12)
    for ($i = 0; $i -lt $n; $i++) {
        $e = $base + $dir + 16 * $i
        $type = [Text.Encoding]::ASCII.GetString($b, $e, 4)
        $id = U32 $b ($e + 4); $size = U32 $b ($e + 8); $off = $base + (U32 $b ($e + 12))
        $safeType = ($type -replace '[^A-Za-z0-9]', '_')
        $folder = Join-Path $dest $safeType
        if ($type -eq 'RGrp') {
            Expand-Grp $b $off $size (Join-Path $folder $id) $grpName
            $index.Add("$grpName,$((Join-Path $folder $id).Substring($Out.Length+1)),RGrp,$id,$size")
            continue
        }
        if (-not (Test-Path $folder)) { New-Item -ItemType Directory -Force $folder | Out-Null }
        $x = $ext[$type]; if (-not $x) { $x = 'bin' }
        $file = Join-Path $folder "$id.$x"
        $k = 2; while (Test-Path $file) { $file = Join-Path $folder "$id-$k.$x"; $k++ }   # same id twice
        $fs = [IO.File]::Create($file); $fs.Write($b, $off, $size); $fs.Close()
        $index.Add("$grpName,$($file.Substring($Out.Length+1)),$type,$id,$size")
    }
}

New-Item -ItemType Directory -Force $Out | Out-Null
foreach ($f in Get-ChildItem $Assets -Filter *.grp) {
    $b = [IO.File]::ReadAllBytes($f.FullName)
    Expand-Grp $b 0 $b.Length (Join-Path $Out $f.BaseName) $f.Name
}
[IO.File]::WriteAllLines((Join-Path $Out 'index.csv'), $index)
$counts = $index | Select-Object -Skip 1 | ForEach-Object { ($_ -split ',')[2] } | Group-Object | ForEach-Object { "$($_.Name)=$($_.Count)" }
"EXTRACTED resources=$($index.Count - 1)  " + ($counts -join ' ')
