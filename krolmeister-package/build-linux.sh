#!/bin/sh
# Part of the Krolmeister Project (2019-2026).

# Builds the packager as one Linux program, krolmeister-package-linux, that needs nothing installed: double-clicked or
# started with no arguments it opens the window; given arguments it is the command-line packager.
#
#   sh build-linux.sh OUT WORK [PYTHON]
#
# OUT receives the program and the reply-logic supplement beside it; WORK holds the private Python environment and
# PyInstaller's work. PYTHON (default python3.13) is the Python the program carries: 3.13, as the Windows programs',
# built with its shared library. The tools come from the Python Package Index only, at the versions and SHA-256 sums in
# build-requirements-linux.txt, and only when they are not already in place. Build on the oldest system the program
# should run on: it runs where the C library is that old or newer.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$1
work=$2
python=${3:-python3.13}
"$python" -c "import sys; sys.exit(sys.version_info[:2] != (3, 13))" || { echo "$python is not Python 3.13" >&2; exit 1; }
mkdir -p "$out" "$work"
venv="$work/venv-3.13"
[ -x "$venv/bin/python" ] || "$python" -m venv "$venv"
py="$venv/bin/python"
if ! "$py" -c "import PyInstaller, py7zr" 2>/dev/null; then
    "$py" -m pip install --quiet --no-deps --require-hashes --only-binary :all: \
        --index-url https://pypi.org/simple -r "$here/build-requirements-linux.txt"
fi
cd "$here"
"$py" -m PyInstaller --noconfirm --clean --onefile --name krolmeister-package-linux \
    --paths src --paths ../krolmeister-extract/src \
    --distpath "$out" --workpath "$work/pyinstaller" --specpath "$work" \
    launcher.py
supplement="$here/../../supplements/reply-logic/reply-logic.krolsup"
[ -f "$supplement" ] || { echo "the reply-logic supplement is missing: $supplement" >&2; exit 1; }
cp "$supplement" "$out/reply-logic.krolsup"
echo "Built $out/krolmeister-package-linux"
