# mac-build

Builds the Faderhaus app and the FH plugins for macOS (Apple silicon and Intel, macOS 11 or later) on GitHub's Macs.

This repo is a workshop, not a download page. Its builds are untested and not notarized by Apple. Finished versions appear in
[`faderhaus`](https://github.com/Faderhaus-vst/faderhaus) and in the repo of each plugin.

- `.github/workflows/build.yml` builds, packs and tests. It never publishes anything, results are workflow artifacts.
- `mac/` holds the build scripts, the small VST3 test host and the macOS changes (`adapt.py`).
- `linux/patches/` holds the changes for Clang and GCC that macOS shares with Linux.
- The rest is the source code of the app. The plugins are fetched from their own repos at their release tag.

License: [GNU AGPLv3](LICENSE)
