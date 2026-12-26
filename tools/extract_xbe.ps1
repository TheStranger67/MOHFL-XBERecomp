# Copies the xbe the build recompiles out of a disc image (.iso) in assets: a whole disc dump or its game partition.
# usage: powershell -NoProfile -ExecutionPolicy Bypass -File tools\extract_xbe.ps1 [assets] [default.xbe]
param([string]$Assets = "assets", [string]$Xbe = "default.xbe")
$ErrorActionPreference = "Stop"
$Sector = 2048
$Magic = [Text.Encoding]::ASCII.GetBytes("MICROSOFT*XBOX*MEDIA")
# the game partition: at the start of a partition dump, behind the video partition in a whole disc dump
$Partitions = @(0, 0x18300000, 0xFD90000, 0x2080000)

function Read-At($fs, [long]$offset, [int]$count) {
    $buf = New-Object byte[] $count
    $fs.Position = $offset
    $done = 0
    while ($done -lt $count) {
        $n = $fs.Read($buf, $done, $count - $done)
        if ($n -le 0) { break }
        $done += $n
    }
    return , $buf
}

function Test-Magic($bytes) {
    for ($i = 0; $i -lt $Magic.Length; $i++) { if ($bytes[$i] -ne $Magic[$i]) { return $false } }
    return $true
}

# the root directory is a binary tree of entries: left and right links in dwords, start sector, size, attributes, name
function Find-Entry($dir, [string]$name) {
    $stack = New-Object System.Collections.Stack
    $stack.Push(0)
    $seen = @{}
    while ($stack.Count) {
        $off = [int]$stack.Pop()
        if ($seen.ContainsKey($off) -or $off + 14 -gt $dir.Length) { continue }
        $seen[$off] = $true
        $left = [BitConverter]::ToUInt16($dir, $off)
        $right = [BitConverter]::ToUInt16($dir, $off + 2)
        if ($left -eq 0xFFFF -and $right -eq 0xFFFF) { continue }
        $entry = [Text.Encoding]::ASCII.GetString($dir, $off + 14, $dir[$off + 13])
        if (-not ($dir[$off + 12] -band 0x10) -and $entry -ieq $name) {
            return @([BitConverter]::ToUInt32($dir, $off + 4), [BitConverter]::ToUInt32($dir, $off + 8))
        }
        if ($left -and $left -ne 0xFFFF) { $stack.Push($left * 4) }
        if ($right -and $right -ne 0xFFFF) { $stack.Push($right * 4) }
    }
    return $null
}

$Assets = (Resolve-Path -LiteralPath $Assets).Path
$copied = $false
foreach ($iso in Get-ChildItem -LiteralPath $Assets -Filter *.iso -File | Sort-Object Name) {
    $fs = [IO.File]::OpenRead($iso.FullName)
    try {
        $base = $null
        foreach ($p in $Partitions) {
            if ($p + 33 * $Sector -gt $fs.Length) { continue }
            if (Test-Magic (Read-At $fs ($p + 32 * $Sector) $Magic.Length)) { $base = [long]$p; break }
        }
        if ($null -eq $base) { continue }
        $vd = Read-At $fs ($base + 32 * $Sector + $Magic.Length) 8
        $root = Read-At $fs ($base + [long][BitConverter]::ToUInt32($vd, 0) * $Sector) ([BitConverter]::ToUInt32($vd, 4))
        $found = Find-Entry $root $Xbe
        if ($null -eq $found) { continue }
        $data = Read-At $fs ($base + [long]$found[0] * $Sector) ([int]$found[1])
        [IO.File]::WriteAllBytes((Join-Path $Assets $Xbe), $data)
        Write-Host "      $Xbe copied from $($iso.Name)"
        $copied = $true
    } finally {
        $fs.Dispose()
    }
    if ($copied) { break }
}
if (-not $copied) {
    Write-Host "      no disc image in assets has $Xbe"
    exit 1
}
exit 0
