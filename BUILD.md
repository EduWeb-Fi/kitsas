# Windows x64 build

The baseline is Kitsas 5.12 A at upstream commit `7ac5560d3f177d3a9b243b96c31520b955c6beb9`. Build results are specific to the source commit and GitHub Actions run shown in the artifact's `BUILD-INFO.txt`.

The Windows package verifies the combined version reported by `kitsas.exe --version`. For `5.12 EW 0.1`, the ZIP name starts with `Kitsas-EW-5.12-ew.0.1-`. The package records the upstream version and build, the combined display version, the source commit and the CI run separately.

## GitHub Actions

Before pushing or compiling a new EW version, increment `KITSAS_EW_VERSION` in `kitsas/ewversio.h`. Use up to three numeric components. A minor change from `0.1` to `0.1.1` gives the ZIP prefix `Kitsas-EW-5.12-ew.0.1.1-`.

Open **Actions → Windows x64 build** in the fork. Pushing a branch or tag starts a run. **Run workflow** becomes available once the workflow is present on the default branch. Download **kitsas-windows-x64** from the completed run and extract the contained release ZIP. Start `Kitsas\kitsas.exe` from the extracted folder.

The workflow uses the `windows-2022` x64 hosted image with Visual Studio 2022 and the Windows SDK. It installs Qt 6.8.3 with QMake, uses pinned Python and aqtinstall versions, and checks the OpenJPEG and jom downloads against recorded SHA-256 digests. jom runs MSVC compilation in parallel. GitHub updates the runner image's compiler and SDK servicing versions. The package records the actual compiler tools and SDK versions, so this procedure reproduces the toolchain family and inputs without promising byte-identical outputs.

## Source requirements

The Windows build script downloads [miniz 3.1.2](https://github.com/richgel999/miniz/releases/tag/3.1.2), verifies the release SHA-256 and sets `KITSAS_MINIZ_DIR` to the extracted source directory. QMake compiles `miniz.c` into the application and tests. The package includes `LICENSE-miniz.txt`. For a direct QMake build, set that environment variable to the directory containing `miniz.c` and `miniz.h`, or extract the verified archive into `dist/miniz-3.1.2`. ZIP export runs offline.

| Component | Source evidence and baseline choice |
| --- | --- |
| Qt | The README gives Qt 6.4 as the minimum and 6.8 for all features. The baseline uses Qt 6.8.3 MSVC 2022 x64. `kitsas/kitsas.pri` requests Gui, Widgets, SQL, PrintSupport, Network, SVG, XML, PDF, PDF Widgets, WebEngine Widgets, Core5Compat and SVG Widgets. Qt WebEngine also uses its Qt Quick, Positioning and WebChannel dependencies. Qt Test is used by the test projects. [Qt 6.8 Windows support](https://doc.qt.io/qt-6.8/windows.html) |
| C++ | Source projects declare `c++14`. The Qt 6 CI invocation selects C++17 and uses the MSVC x64 toolchain compatible with the official Qt WebEngine binaries. |
| OpenJPEG and Windows SDK | The Windows QMake scope of `kitsas/kitsas.pro` links `openjp2` and `bcrypt`. It hardcodes a relative SDK directory for OpenJPEG. The script passes the pinned release's import library path to QMake. `bcrypt` comes from the Windows SDK. [OpenJPEG 2.5.0 release](https://github.com/uclouvain/openjpeg/releases/tag/v2.5.0) |
| libzip and Poppler | The upstream app enables `USE_ZIPLIB` and `-lzip` on Linux. The Windows entries are commented out. Poppler Qt 5 appears in older test project declarations. The native Windows application uses Qt PDF, and the baseline preserves the upstream Windows feature set. |
| Packaging | `windeployqt --release` gathers Qt DLLs, plugins and WebEngine resources. The script stages the x64 MSVC runtime and OpenJPEG DLL. Upstream's `kaanna-Windows.sh` and `kaanna-mxe.sh` use older 32-bit MXE cross-build recipes. No installer project was found in the reviewed tree. The baseline ships a ZIP. [Qt Windows deployment guide](https://doc.qt.io/qt-6.8/windows-deployment.html) |

## Reproduce locally if needed

On a build machine with Visual Studio 2022 x64 C++ tools, Windows SDK, PowerShell 7 and Python 3.12, use the same Qt installation and script as CI. Opening the shipped ZIP on Windows 11 needs none of these build tools.

```powershell
python -m pip install aqtinstall==3.3.0
python -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --outputdir "$env:TEMP\Qt" --modules qt5compat qtpositioning qtwebchannel qtwebengine qtpdf
.\.github\scripts\windows-build.ps1 -QtDir "$env:TEMP\Qt\6.8.3\msvc2022_64" -OutputDir "$env:TEMP\kitsas-package"
```

Builds occur in a fresh subdirectory of the output path. The script checks the package for the Windows platform and QSQLITE plugins, WebEngine subprocess and resources, and the MSVC runtime. It starts the packaged executable with `--version` using a minimal PATH. On the hosted runner it also starts the normal application with a copy of the upstream database fixture and checks that the app reaches its local SQLite initialization route. The additional Windows 11 desktop and reporting checks below cover interactive use.

## Verification and troubleshooting

The `finvoice` job builds `unittest/finvoice/finvoice.pro` with Qt 6.8.3 and runs the codec tests on Windows. To reproduce the job with the same Qt installation as above, add `-FinvoiceOnly` to the script invocation. The `windows-x64` job builds the full application separately. Windows MSXML 6 is a system component. The codec validates against the bundled XSD with external resolution disabled. The CI script verifies its SHA-256 before building.

- The Windows job targets seven upstream Qt Test programs. `AlvLaskelmaTesti` and `testit` retain older Poppler Qt 5 declarations. A separate Qt 6 test-project cleanup is required before counting them as executed. The standalone PDF and statement utilities use their own project files and inputs.
- For a Windows 11 desktop check, copy `unittest/data/oy.kitsas` to a writable temporary folder outside protected folders. SQLite needs write access beside the database for its WAL and shared-memory files. Open the copy with the unpacked application. The fixture is named **Testi Oy**, uses SQLite schema 24 and passes SQLite `quick_check`. Check that a ledger or report displays data. For migration verification, use a separate older synthetic file, accept the in-app upgrade, reopen it, and compare postings and balances. Do not open live accounting files during verification.
- A QMake unknown-module error usually indicates a different Qt kit or missing `qtwebengine` or `qtpdf` extensions. Check `qmake -v` and kit architecture. A missing `openjp2.lib` error points to the archive or QMake search path. Inspect the first compilation or link error before the downstream jom failure.
- For startup errors, run from an extracted ZIP with its directory layout intact. `QT_DEBUG_PLUGINS=1` can help diagnose missing or incompatible Qt plugins locally. If SQLite is unavailable, first check `sqldrivers\qsqlite.dll`. If the embedded viewer fails, check `QtWebEngineProcess.exe`, `resources` and `translations\qtwebengine_locales`.
