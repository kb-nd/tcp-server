# ===========================================================================
#  download_sqlite.ps1
#  Letölti a hivatalos SQLite amalgamation fájlokat (sqlite3.h, sqlite3.c)
#  ebbe a mappába. Futtasd a tcp-server/ gyökérkönyvtárból:
#      .\sqlite\download_sqlite.ps1
# ===========================================================================
$ErrorActionPreference = "Stop"

$Here = Split-Path -Parent $MyInvocation.MyCommand.Definition
Set-Location $Here

$SQLiteVersion = "3450100"   # 3.45.1
$Base = "https://www.sqlite.org/2024/sqlite-amalgamation-$SQLiteVersion.zip"
$Zip = Join-Path $Here "sqlite.zip"

Write-Host "==> Letöltés: $Base"
Invoke-WebRequest -Uri $Base -OutFile $Zip -UseBasicParsing

Write-Host "==> Kicsomagolás..."
Expand-Archive -Path $Zip -DestinationPath $Here -Force

$Extracted = Get-ChildItem -Directory -Filter "sqlite-amalgamation-*" | Select-Object -First 1
if ($Extracted) {
    Copy-Item (Join-Path $Extracted.FullName "sqlite3.h") $Here -Force
    Copy-Item (Join-Path $Extracted.FullName "sqlite3.c") $Here -Force
    Remove-Item $Extracted.FullName -Recurse -Force
}

Remove-Item $Zip -Force

if ((Test-Path (Join-Path $Here "sqlite3.h")) -and (Test-Path (Join-Path $Here "sqlite3.c"))) {
    Write-Host "==> Kész. sqlite3.h és sqlite3.c a helyén van: $Here"
} else {
    Write-Error "HIBA: a letöltés nem sikerült."
    exit 1
}
