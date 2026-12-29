# Kitsas-EW project instructions

## Windows builds

- Before pushing or compiling a new EW version, increment `KITSAS_EW_VERSION` in `kitsas/ewversio.h` once for that version. Use at most three numeric components. For a minor change, go from `0.1` to `0.1.1`, then `0.1.2`. Check against the previous build before starting the next one.
GitHub Actions runs the Windows x64 workflow on branch and tag pushes and on manual dispatch. Builds can take more than 30 minutes.

- Keep changes local while a build is running. Wait for Jari to tell you when to continue before pushing or starting another run.
- When you start a build, tell Jari which branch and commit it covers, include the run link if available, and ask him to let you know when it finishes. End the turn without waiting for completion.
- Leave the run alone until Jari asks you to check it or tells you to resume. Skip status polling, log checks, scheduled monitoring and automatic retries. Continue independent local work if requested.
- On resumption, check the reported run and verify its results before describing the build as successful.

## Computer Use

Get Jari's explicit permission before using Computer Use for browser or desktop interaction. Use Git, GitHub tools and the command line for routine repository work.
