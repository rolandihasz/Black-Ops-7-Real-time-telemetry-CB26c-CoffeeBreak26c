param(
    [string]$Version = "v1.0.0"
)

$ErrorActionPreference = "Stop"
$RootDir = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $RootDir "build\release-win"
$PkgName = "CoffeeBreak-$Version-windows-x86_64"
$StageDir = Join-Path $RootDir "releases\$PkgName"

$QtBinDir = (& qmake -query QT_INSTALL_BINS).Trim()
if ($QtBinDir -and (Test-Path $QtBinDir)) {
    $env:PATH = "$QtBinDir;$env:PATH"
}
$QmakeSpec = (& qmake -query QMAKE_SPEC).Trim()

if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
Push-Location $BuildDir
qmake "$RootDir\cb26.pro" "CONFIG+=release"
if ($LASTEXITCODE -ne 0) { throw "qmake failed with exit code $LASTEXITCODE" }

if ($QmakeSpec -like "*msvc*") {
    if (Test-Path "Makefile.Release") {
        nmake -f Makefile.Release
    } else {
        nmake
    }
} else {
    mingw32-make -j4
}
if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE" }
Pop-Location

$ExeObj = Get-ChildItem -Path $BuildDir -Recurse -Filter "cb26.exe" | Select-Object -First 1
if (-not $ExeObj) {
    throw "Compiled executable cb26.exe not found in $BuildDir"
}

if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

Copy-Item $ExeObj.FullName (Join-Path $StageDir "cb26.exe")
foreach ($asset in @("eagle_eye_model.pth", "eagle_eye_weights.bin", "LICENSE", "README.md")) {
    $src = Join-Path $RootDir $asset
    if (Test-Path $src) { Copy-Item $src $StageDir }
}

python (Join-Path $RootDir "scripts\seed_clean_db.py") (Join-Path $StageDir "coffeebreak.db")
if ($LASTEXITCODE -ne 0) { throw "seed_clean_db.py failed" }

windeployqt --release --no-translations (Join-Path $StageDir "cb26.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

$ZipPath = Join-Path $RootDir "releases\$PkgName.zip"
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Compress-Archive -Path "$StageDir\*" -DestinationPath $ZipPath
Write-Host "==> Packaged Windows release: $ZipPath"
