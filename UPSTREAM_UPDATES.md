# Maintaining the Kitsas fork

The public fork is `EduWeb-Fi/kitsas`. The reference upstream is `https://github.com/artoh/kitupiikki.git`, and the first reviewed source revision is `7ac5560d3f177d3a9b243b96c31520b955c6beb9` (5.12 A). The initial Windows build branch adds CI and documentation. It contains no accounting source changes.

## Update procedure

1. Check that `origin` points to the fork and `upstream` points to `artoh/kitupiikki`. Add the upstream remote if it is absent.
2. Fetch upstream branches and tags. Choose the published tag or exact reviewed source commit. Check the source version, dependency and schema changes before merging.
3. Create a new integration branch from the fork's current development branch and merge the selected upstream ref there. Preserve the upstream merge history. Resolve conflicts at the smallest relevant seam, especially the QMake project, delivery selector, settings and local voucher persistence.
4. Update the upstream revision recorded by the Windows build script and the corresponding review notes. Keep the version and build in `kitsas/versio.h` aligned with upstream. Set the custom revision in `kitsas/ewversio.h`. The display version combines them as `5.12 EW 0.1` for Kitsas 5.12 and EW revision 0.1.
5. Run Windows CI and verify a packaged launch, current and older fixture database copies, sales and purchase ledgers, representative reports, VAT and the enabled independent operator flows. Exercise retries and database switching with fake or sandbox data.
6. Review and merge the integration branch. Apply a distinct custom release tag such as `kitsas-ew/5.12-ew.0.1` to the reviewed merge. Retain the ZIP and its build information. Update the upstream revision used for the next source assessment.

```powershell
git remote -v
git remote add upstream https://github.com/artoh/kitupiikki.git
git fetch upstream --tags
git switch -c update/kitsas-5.x
git merge <upstream-tag-or-commit>
```

Run the remote-add command only for a clone without that remote. Use a real upstream reference in the final command.

## Tracking custom changes

Keep operator transport, Finvoice mapping and integration persistence in a dedicated source directory. In each changeset, record upstream files touched and the reason for each hook. Keep CI/dependencies, format and mapping, operator transport, accounting integration and UI changes in separate commits. Retain upstream attribution and license information in distributed builds. Review the repository's redistribution and naming requirements when branding the customized application.
