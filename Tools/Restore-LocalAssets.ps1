# Run with the editor closed. Only missing files are installed.
param([string]$Archive)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Archive) { $Archive = Join-Path $root 'LocalBackups\MajorArena-Assets.zip' }
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = $null
$restored = 0
$verified = 0
try {
    foreach ($line in Get-Content -LiteralPath (Join-Path $PSScriptRoot 'LocalAssets.sha256')) {
        if ($line -notmatch '^([0-9a-f]{64})  (Content/(?:Arena/[a-zA-Z0-9_ /-]+|StarterContent/Maps/[a-zA-Z0-9_]+_BuiltData)\.uasset)$') {
            throw "Unexpected asset manifest entry: $line"
        }
        $hash = $Matches[1]
        $relative = $Matches[2]
        $destination = Join-Path $root $relative
        if (Test-Path -LiteralPath $destination) {
            if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne $hash) {
                throw "Existing file differs. Preserved local edits in $relative"
            }
        } else {
            if (!$zip) { $zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $Archive).Path) }
            $entry = $zip.GetEntry($relative)
            if (!$entry) { throw "Asset missing from archive: $relative" }
            [IO.Directory]::CreateDirectory((Split-Path -Parent $destination)) | Out-Null
            $temp = "$destination.$([guid]::NewGuid()).tmp"
            try {
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $temp, $false)
                if ((Get-FileHash -LiteralPath $temp -Algorithm SHA256).Hash -ne $hash) {
                    throw "Archive checksum mismatch: $relative"
                }
                [IO.File]::Move($temp, $destination)
                $restored++
            } finally {
                if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
            }
        }
        $verified++
    }
} finally {
    if ($zip) { $zip.Dispose() }
}
Write-Output "Restored $restored files. Verified $verified local assets."
