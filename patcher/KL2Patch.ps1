# KL2CleanCam data patcher
# Applies (or with -Undo, reverts) small in-place patches inside Kane & Lynch 2's level archives.
# Lists contain no game data: originals are identified by SHA-256 and restored from the backup
# (<archive>.zip.bak) that this script makes of your own files the first time it changes them.
#
# List format (one patch per line):
#   zip|entry|offset|length|sha256 of original bytes|new bytes|description
#   new bytes = hex:<hex>  |  zero:<count>  |  file:<name in the data folder>
param(
    [Parameter(Mandatory = $true)][string]$List,
    [switch]$Undo
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$here    = Split-Path -Parent $MyInvocation.MyCommand.Path
$dataDir = Join-Path $here 'data'
$game    = Split-Path -Parent $here
$sha     = [Security.Cryptography.SHA256]::Create()

function Get-Sha([byte[]]$b) { -join ($sha.ComputeHash($b) | ForEach-Object { $_.ToString('x2') }) }

function Get-NewBytes($row) {
    $spec = $row.New
    if ($spec -match '^zero:(\d+)$') { $b = New-Object byte[] ([int]$Matches[1]); return ,$b }
    if ($spec -match '^hex:([0-9a-fA-F]+)$') {
        $h = $Matches[1]; $b = New-Object byte[] ($h.Length / 2)
        for ($i = 0; $i -lt $b.Length; $i++) { $b[$i] = [Convert]::ToByte($h.Substring($i * 2, 2), 16) }
        return ,$b
    }
    if ($spec -match '^file:(.+)$') { $b = [IO.File]::ReadAllBytes((Join-Path $dataDir $Matches[1])); return ,$b }
    throw "Bad patch spec: $spec"
}

# Reads every requested region of one archive entry in a single forward pass.
function Read-Regions([string]$zipPath, [string]$entryName, $rows) {
    $res = @{}
    $zip = [IO.Compression.ZipFile]::OpenRead($zipPath)
    try {
        $entry = $zip.GetEntry($entryName)
        if (-not $entry) { throw "$entryName not found in $zipPath" }
        $s = $entry.Open()
        try {
            $pos = [long]0; $tmp = New-Object byte[] 1048576
            foreach ($r in ($rows | Sort-Object Offset)) {
                $skip = $r.Offset - $pos
                if ($skip -lt 0) { throw 'Overlapping patches in list' }
                while ($skip -gt 0) {
                    $n = $s.Read($tmp, 0, [int][Math]::Min($tmp.Length, $skip))
                    if ($n -le 0) { throw "Unexpected end of $entryName" }
                    $skip -= $n; $pos += $n
                }
                $buf = New-Object byte[] $r.Length; $got = 0
                while ($got -lt $r.Length) {
                    $n = $s.Read($buf, $got, $r.Length - $got)
                    if ($n -le 0) { throw "Unexpected end of $entryName" }
                    $got += $n
                }
                $pos += $r.Length
                $res[$r.Offset] = $buf
            }
        } finally { $s.Dispose() }
    } finally { $zip.Dispose() }
    return $res
}

$listPath = if ([IO.Path]::IsPathRooted($List)) { $List } else { Join-Path $dataDir $List }
$rows = Get-Content $listPath | Where-Object { $_ -and -not $_.StartsWith('#') } | ForEach-Object {
    $p = $_.Split('|')
    [pscustomobject]@{ Zip = $p[0]; Entry = $p[1]; Offset = [long]$p[2]; Length = [int]$p[3]; Orig = $p[4]; New = $p[5]; Note = $p[6] }
}

$changedAny = $false
foreach ($zg in ($rows | Group-Object Zip)) {
    $zipPath = Join-Path $game $zg.Name
    $bakPath = "$zipPath.bak"
    if (-not (Test-Path $zipPath)) { Write-Warning "Missing $($zg.Name) - skipped"; continue }
    if ($Undo -and -not (Test-Path $bakPath)) { Write-Warning "$($zg.Name): no backup found - use Steam > Verify integrity of game files"; continue }

    # work out what to write, without touching anything yet
    $plan = @(); $problem = $false
    foreach ($eg in ($zg.Group | Group-Object Entry)) {
        $cur  = Read-Regions $zipPath $eg.Name $eg.Group
        $orig = if ($Undo) { Read-Regions $bakPath $eg.Name $eg.Group } else { $null }
        foreach ($r in $eg.Group) {
            $newB = Get-NewBytes $r
            $curH = Get-Sha $cur[$r.Offset]; $newH = Get-Sha $newB
            if ($Undo) {
                $o = $orig[$r.Offset]
                if ((Get-Sha $o) -ne $r.Orig) { Write-Warning "$($zg.Name): backup does not match the original game data ($($r.Note))"; $problem = $true; break }
                if ($curH -eq $r.Orig) { continue }                       # already original
                if ($curH -ne $newH) { Write-Warning "$($zg.Name): data was changed by something else ($($r.Note)) - left alone"; continue }
                $plan += [pscustomobject]@{ Entry = $r.Entry; Offset = $r.Offset; Bytes = $o; Note = $r.Note }
            } else {
                if ($curH -eq $newH) { continue }                         # already patched
                if ($curH -ne $r.Orig) { Write-Warning "$($zg.Name): unexpected data ($($r.Note)) - this archive was left unchanged"; $problem = $true; break }
                $plan += [pscustomobject]@{ Entry = $r.Entry; Offset = $r.Offset; Bytes = $newB; Note = $r.Note }
            }
        }
        if ($problem) { break }
    }
    if ($problem) { continue }
    if ($plan.Count -eq 0) { Write-Host "$($zg.Name): nothing to do."; continue }

    if (-not $Undo -and -not (Test-Path $bakPath)) {
        Write-Host "$($zg.Name): backing up original..."
        Copy-Item $zipPath $bakPath
    }
    Write-Host "$($zg.Name): writing $($plan.Count) change(s)..."
    $zip = [IO.Compression.ZipFile]::Open($zipPath, [IO.Compression.ZipArchiveMode]::Update)
    try {
        foreach ($pe in ($plan | Group-Object Entry)) {
            $s = $zip.GetEntry($pe.Name).Open()
            try { foreach ($c in $pe.Group) { [void]$s.Seek($c.Offset, 'Begin'); $s.Write($c.Bytes, 0, $c.Bytes.Length) } }
            finally { $s.Dispose() }
        }
    } finally { $zip.Dispose() }
    $changedAny = $true
}
if ($changedAny) { Write-Host 'Done.' } else { Write-Host 'Done - no files needed changing.' }
