# Part of the Krolmeister Project (2019-2026).

# Builds the portable executables in build-dirs\package\dist at the top of the workspace, beside the repository
# folder (no installation needed to run them):
#
#   krolmeister-package.exe      windowed: double-click for the GUI, no terminal window
#   krolmeister-package-cli.exe  console: for scripts and terminal use
#   reply-logic.krolsup          the reply-logic supplement (games 6 to 9 and 11), found by the packager beside it
#
# Uses its own virtual environment under build-dirs\package\build so nothing is installed system-wide; PyInstaller
# works in the working data's build-dirs\package. Nothing the build makes stays inside the repository.
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $here
$out = Join-Path (Resolve-Path (Join-Path $here "..\..")) "build-dirs\package"
New-Item -ItemType Directory -Force (Join-Path $out "build") | Out-Null

$venv = Join-Path $out "build\venv"
if (-not (Test-Path $venv)) { python -m venv $venv }
$py = Join-Path $venv "Scripts\python.exe"
# The tools are installed at the versions in build-requirements.txt, and only when one is missing or at another
# version, so a build with them in place needs no network and repeats exactly.
$requirements = Join-Path $here "build-requirements.txt"
$wanted = Get-Content $requirements | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith("#") }
$have = & $py -m pip freeze
$missing = $wanted | Where-Object { $have -notcontains $_ }
if ($missing) {
    Write-Host "Installing: $($missing -join ', ')"
    & $py -m pip install --quiet -r $requirements
    if ($LASTEXITCODE -ne 0) { throw "could not install the tools in $requirements" }
}

# PyInstaller's working folders go to the working data's build folder, which no file-syncing mirror watches: a mirrored
# folder keeps files open while it copies them, and PyInstaller then cannot clear its work from the last build.
$data = python -c "import sys; sys.path.insert(0, r'$here\..\krolmeister-engine\tools'); import workspace; print(workspace.DATA)"
if ($LASTEXITCODE -ne 0 -or -not $data) { throw "could not find the working data folder" }
$work = Join-Path $data "build-dirs\package"
New-Item -ItemType Directory -Force $work | Out-Null

$launcher = Join-Path $here "launcher.py"
$variants = @(
    @{ Name = "krolmeister-package"; Mode = "--windowed" },
    @{ Name = "krolmeister-package-cli"; Mode = "--console" }
)
foreach ($v in $variants) {
    & $py -m PyInstaller --noconfirm --clean --onefile $v.Mode --name $v.Name `
        --paths src --paths ..\krolmeister-extract\src `
        --distpath (Join-Path $out "dist") --workpath (Join-Path $work "pyinstaller-$($v.Name)") `
        --specpath $work `
        $launcher
    if ($LASTEXITCODE -ne 0) { throw "PyInstaller failed for $($v.Name)" }
    Write-Host "Built $(Join-Path $out "dist\$($v.Name).exe")"
}

# The reply-logic supplement ships beside the executables, where the packager's search of its own folder finds it
# (games 6 to 9 and 11). Only that one file: the workspace's supplements folder holds others that must never ship.
$supplement = Join-Path (Resolve-Path (Join-Path $here "..\..")) "supplements\reply-logic\reply-logic.krolsup"
if (-not (Test-Path $supplement)) { throw "the reply-logic supplement is missing: $supplement" }
Copy-Item -LiteralPath $supplement -Destination (Join-Path $out "dist\reply-logic.krolsup") -Force
Write-Host "Copied $(Join-Path $out "dist\reply-logic.krolsup")"
