Windows build of Robot vs exMBO v0.8.0-rc14, fork release v0.8.0-rc14-fix2.

Changes since v0.8.0-rc14-fix1:

- Ordered input channel: the per-peer input-ordinal reset shipped in fix1 is reverted, following upstream PR #19 (`revert-pr-11`), which undid #11 while upstream prepares its replacement. Both players should update to this build.
- Online determinism: an RCP/RSQRT site that cannot take a direct stub (a short legacy encoding with no room for a 5-byte jump and no byte to chain into) is now kept as an `int3` trap and computed exactly in the trap handler with the same 12-bit result as the stubs, instead of switching exact FP off. VEX encodings the stubs cannot express are still refused (exact FP stays off: offline only). The shipped image's 1258 sites are all rewritten directly, so this is a fallback for other images.
- Upstream main after rc14: PR #17 creates the missing MBON save seed before starting the game (the fork's implementation, now upstream) and PR #18 updates the Discord presence test. No behavior change from fix1.
- Build only: dependency downloads retry transient failures, re-fetch a cached file whose SHA-256 no longer matches its pin, and verify a download before it enters the cache; signature downloads retry the same way. The packaged files are unchanged by this.

Unchanged from v0.8.0-rc14-fix1: upstream rc14 (exact `1/x` and `1/sqrt(x)` online determinism with the compat gate, relay packet-loss recovery through reverse NACK, built-in BGM MP3 import, launcher gamepad support, `--version`, ground-missing and black-flash fixes, faster exit on Windows after a match, Menu ○ confirm for the Asia build), ShadNet client TCP keepalive, launcher Home Player name / profile 1 sync, save seed, Home invite save and restore, `CUSA15006` support, `link_modules` 16 KiB page rounding, and the np_matching2 non-blocking handshake queue.

Install: `bin/exmbo.exe` and `bin/gpu/exmbonet.dll` are a matched pair (the loader pins the DLL's SHA-256), so replace both files in the existing game directory; also replace `exMBO-Launcher.exe`, `run.py`, `scripts/` and `patches/` from the zip. Keep `game/`, `user/`, `out/` and `settings.json` as they are.
