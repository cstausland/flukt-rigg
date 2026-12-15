# Releasing

Rigg's repository is public since 2 December 2026, with GitHub's private vulnerability reporting (`SECURITY.md`), dependency alerts and secret scanning turned on. Nothing in the repository publishes anything by itself: the release workflow runs only for a version tag that is pushed, or when started by hand, and publishing on PyPI or npm waits for the owner's approval.

## Before the first release

The release publishes without passwords or tokens, through the trusted publishing of PyPI and npm. Each needs to know this repository once:

1. **PyPI and TestPyPI.** In each, under "Your projects", "Publishing", add a pending trusted publisher: the project `flukt-rigg`, the owner `cstausland`, the repository `flukt-rigg`, the workflow `release.yml`, and the environment `pypi` (on PyPI) or `testpypi` (on TestPyPI).
2. **npm.** Publishing on npm needs the package to exist with a trusted publisher. For the first version: on npmjs.com, publish it once by hand (`npm publish build/emscripten/web --access public` after building it, logged in with `npm login`; or the folder `npm` from a run of the release workflow), then in the package's settings add a trusted publisher: GitHub Actions, the repository `cstausland/flukt-rigg`, the workflow `release.yml`, the environment `npm`. Under its allowed actions, allow `npm publish`: a trusted publisher made since September 2026 may otherwise only stage a version, and the workflow publishes. npm drops a new trusted publisher that hasn't published within two days, so add it shortly before a release that changes the version.

Rigg 0.1.0 went to npm by hand on 2 December 2026, built on a local copy of Flukt whose library is that of Flukt `v0.2.0`; so Rigg 0.1.0 names Flukt `v0.2.0` in `cmake/Flukt.cmake`, and the Python package matches it. The workflow's npm job leaves a version that is already on npm alone, so the tag `v0.1.0` publishes on PyPI only, and the trusted publisher on npm was first needed for 0.2.0.

Rigg 0.2.0 went out through the workflow on 15 December 2026, on PyPI and on npm, through the trusted publishers of both, with npm's provenance. Its trial run found that GCC and Clang on ARM fused multiplications and additions, so Rigg now builds without them; and GitHub had no macOS runner for it within 15 minutes, which re-running the job that was cancelled mended.

The repository's environments `pypi`, `testpypi` and `npm` exist; `pypi` and `npm` require the owner's approval (Settings, Environments), so a release stops before it publishes until the owner approves it in the workflow's run.

## Releasing

1. Make sure `CHANGELOG.md` lists what a user may notice, under the version being released, with the date; and that the version in `CMakeLists.txt` is that version.
2. To try first: start the workflow Release by hand (Actions, Release, "Run workflow"). With the target `nowhere` it builds and tests the wheels on Linux, Windows and macOS for every supported Python version, the source distribution and the npm package, and publishes nothing; with `testpypi` it also publishes the Python package on TestPyPI, and `pip install -i https://test.pypi.org/simple/ flukt-rigg` then installs it.
3. To release: push the version's tag, such as `git tag v0.2.0 && git push origin v0.2.0`. The workflow checks that the tag matches the version, builds and tests everything again, and, once approved, publishes on PyPI and then on npm.

The Python package builds Flukt from its release named in `cmake/Flukt.cmake`, so that release must be on GitHub; a version of Rigg should name a released Flukt, not a branch.
