# Third-party notices

The parts made by others that Krolmeister includes, and their licenses, for anyone distributing or building it.
Krolmeister itself is under the MIT license (see [LICENSE](LICENSE)); each part below is under its own terms. Their full
license texts are kept beside them in `krolmeister-engine/core/third_party/`, and are included with every build that
contains them.

| Part | Version | Where | License |
|---|---|---|---|
| Lua | 5.1.5 | `third_party/lua/` | MIT-style (Copyright © 1994-2012 Lua.org, PUC-Rio; see `COPYRIGHT`) |
| Box2D | 2.0.1 | `third_party/box2d/` | zlib-style (Copyright © 2006-2007 Erin Catto; see `License.txt`) |
| FDLIBM | 5.3 | `third_party/fdlibm/` | Sun Microsystems' notice: free to use, copy, modify and distribute, provided the notice is preserved (in each file; see `README.txt`) |
| stb_image, stb_truetype, stb_vorbis | stb_vorbis 1.25: https://github.com/nothings/stb, commit 21866938 (2026-12-11), `stb_vorbis.c` unmodified (SHA-256 97a8febc738e6a29fafc8d8bc557c7f17ad3db7ba6544485f59395cc6008b764) | `third_party/stb/` | MIT or public domain, at the user's choice (Copyright © 2017 Sean Barrett; see `LICENSE`) |
| OTS (OpenType Sanitizer), which checks the fonts of NEO games | 9.3.0: https://github.com/khaledhosny/ots, tag v9.3.0 (commit 884861e0), from the release archive `ots-9.3.0.tar.xz` (SHA-256 23814f8e90ee77379f54e86a012c09bba2d133940e5257546b29cf087a73beec); its `src/` and `include/` unmodified, without the Graphite tables, its tools and tests. Built without zlib and the WOFF2 decoder (two headers of the project's own, `stand-ins/`, take their place), so it reads plain TrueType and OpenType fonts only | `third_party/ots/` | BSD 3-clause (Copyright © 2009-2017 The OTS Authors; see `LICENSE`) |
| Arimo (font) | — | `third_party/fonts/arimo/` | SIL Open Font License 1.1 (see `OFL.txt`) |
| DejaVu Sans and DejaVu Sans Condensed (fonts) | — | `third_party/fonts/dejavu/` | Bitstream Vera and Arev font licenses; DejaVu changes in the public domain (see `LICENSE`) |
| TeX Gyre Cursor (font) | — | `third_party/fonts/tex-gyre-cursor/` | GUST Font License 1.0 (see `GUST-FONT-LICENSE.txt`) |
| Wine's Tahoma, regular and bold (fonts) | Wine source tree, commit 8233e7e4 (2026-12-21); unmodified | `third_party/fonts/wine-tahoma/` | GNU LGPL 2.1 (Copyright © 2004 Larry Snyder, based on Bitstream Vera Sans; see `COPYING.LIB` and `PROVENANCE.txt`). Source, including the editable `fonts/tahoma.sfd` and `fonts/tahomabd.sfd`: https://gitlab.winehq.org/wine/wine |

## Packager programs

The packager programs (`krolmeister-package.exe` and `krolmeister-package-cli.exe`, built by
`krolmeister-package/build.ps1`) are made with PyInstaller, at the versions fixed in
`krolmeister-package/build-requirements.txt`. They carry a Python runtime and the libraries below, each
under its own terms. Each library's full license text ships with its source distribution on the Python Package Index
(`https://pypi.org/project/<name>/`).

| Part | Version | Role | License |
|---|---|---|---|
| Python | 3.13 | runtime | Python Software Foundation License 2.0 |
| Tcl/Tk (through Python's tkinter) | 8.6 | the packager's window | BSD-style Tcl/Tk license |
| PyInstaller bootloader | 6.22 | starts the program | GPL 2.0 or later, with an exception that allows distributing programs built with it under any license |
| py7zr | 1.1 | reads .7z disc images | LGPL 2.1 or later |
| pyppmd, pybcj, inflate64, multivolumefile | 1.3, 1.0, 1.0, 0.2 | py7zr's compression methods and split archives | LGPL 2.1 or later |
| backports.zstd | 1.8 | py7zr's Zstandard support | Python Software Foundation License 2.0 |
| brotli | 1.2 | py7zr's Brotli support | MIT |
| pycryptodomex | 3.24 | py7zr's encrypted archives | BSD 2-clause, with parts in the public domain |
| psutil | 7.2 | used by py7zr | BSD 3-clause |
| texttable | 1.7 | used by py7zr | MIT |

The LGPL libraries are included unmodified, as separate Python modules inside the program. Their sources are
available from the Python Package Index at the versions named above, and `build.ps1` rebuilds the programs from this
repository, so anyone can build them with changed versions of those libraries.

The Linux packager program (`krolmeister-package-linux`, built by `krolmeister-package/build-linux.sh` at the versions
fixed in `krolmeister-package/build-requirements-linux.txt`) carries the same parts as the Windows programs, at the same
versions, under the terms above.

## Video formats

The Bink video decoders (`krolmeister-engine/core/src/media/bink1.cpp` and `bink2.cpp`) are the project's own code.
Their constant tables (`bink1_tables.h`, `bink2_tables.h`, `bink2_flat.h`: codes, scan orders, quantizer scales and
weights, audio band edges and run lengths) are facts of the formats. The decoding methods were learned from the public
descriptions of the formats, among them FFmpeg's Bink decoder (first generation) and the Bink 2 decoders of Librempeg
and NihAV, whose authors are thanked here; FFmpeg's decoder was also the reference the first-generation decoder's
pictures and sound were checked against.
