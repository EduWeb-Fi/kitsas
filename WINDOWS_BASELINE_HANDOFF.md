# Windows baseline handoff

Work paused on December 22, 2026 at the user's request.

## Checkout

- Local Git repository is the nested `kitsas` directory. The parent `Kitsas-EW` directory is the desktop workspace.
- `origin` is [EduWeb-Fi/kitsas](https://github.com/EduWeb-Fi/kitsas). The local `upstream` remote points to [artoh/kitupiikki](https://github.com/artoh/kitupiikki).
- The working branch is [`kitsas-ew/windows-baseline`](https://github.com/EduWeb-Fi/kitsas/tree/kitsas-ew/windows-baseline). Last pushed commit at pause was `11808f44`. Upstream baseline `7ac5560d3f177d3a9b243b96c31520b955c6beb9` reports Kitsas 5.12 A. The branch contains build and documentation changes. Application and upstream test sources match the baseline. `master` was left untouched.

## Work completed

- Reviewed the local database, invoicing, Finvoice, Kitsas server dependencies, Windows build requirements and test projects. Findings are in [ARCHITECTURE.md](ARCHITECTURE.md).
- Compared the official Maventa and Finago Apix APIs and commercial terms. Recommended Maventa for an independent sandbox pilot, subject to direct production API eligibility and pricing for all four organizations. The upstream Maventa client uses Kitsas services even for local databases. See [EINVOICING_ANALYSIS.md](EINVOICING_ANALYSIS.md).
- Documented implementation stages and maintenance in [EINVOICING_PLAN.md](EINVOICING_PLAN.md) and [UPSTREAM_UPDATES.md](UPSTREAM_UPDATES.md). No functional e-invoicing changes have started.
- Created [.github/workflows/windows-build.yml](.github/workflows/windows-build.yml), the build script and [BUILD.md](BUILD.md). The job uses Windows Server 2022, MSVC x64 and Qt 6.8.3. It builds the upstream app, deploys Qt and runtimes, runs selected upstream tests, checks startup with the deployed package, and attempts to open a copy of the upstream `Testi Oy` database. The source fixture passed SQLite `quick_check` and has schema version 24.

## Cloud build results

| Run | Last observation |
| --- | --- |
| [50974377034](https://github.com/EduWeb-Fi/kitsas/actions/runs/50974377034) | Qt installation passed. Build failed before compilation because Windows treated the build and package directories as the same name. Fixed in `5fe12ae8`. |
| [50974919611](https://github.com/EduWeb-Fi/kitsas/actions/runs/50974919611) | Cancelled during the serial nmake build. |
| [50975422470](https://github.com/EduWeb-Fi/kitsas/actions/runs/50975422470) | Passed on commit `11808f44`. Parallel jom build, seven Qt Test executables, packaged startup, SQLite initialization and [artifact upload](https://github.com/EduWeb-Fi/kitsas/actions/runs/50975422470/artifacts/17514866143) all succeeded. |

The successful job used the upstream 5.12 A application sources. The workflow tests the deployed directory before compressing it. The local verification uses the extracted release ZIP.

## Windows 11 verification

On December 25, 2026, the downloaded artifact matched GitHub's SHA-256 digest. The extracted Windows x64 executable reported `kitsas 5.12`. The protected repository location blocked the first database open. A fresh copy of `unittest/data/oy.kitsas` under the user's local temporary directory opened successfully. The title was `Testi Oy - Kitsas 5.12 [Harjoittelu]`. The startup log recorded local initialization, account balance and sales invoice queries. The fixture had no logo attachment. Folder protection stayed enabled.

The release ZIP is under `dist/50975422470/` with SHA-256 `02F51FDD6617D02B5EEFBAA0F566527E771D78F257B7BE19E61709369F2FC6E4`. The local test covered startup and database access. Interactive reporting and older-schema migration checks remain open. Obtain approval before changing application functionality.
