# Going public and releasing

Rigg's repository is private until its owner makes it public. These are the steps, in order. Nothing in the repository publishes anything by itself: the release workflow runs only for a version tag that is pushed, or when started by hand.

## Making the repository public

1. On GitHub, in the repository's Settings, General, "Danger Zone": change the visibility to public.
2. In Settings, "Code security": turn on private vulnerability reporting (`SECURITY.md` asks for it), and the dependency and secret alerts.
3. Flukt's `docs/vehicles.md` calls Rigg "not yet published": it can then link to https://github.com/cstausland/flukt-rigg (a change in Flukt).

Public repositories have no limit on GitHub's build minutes, so the comment at the top of `.github/workflows/ci.yml` can then go, and more jobs can run on every push.

## Before the first release

The release publishes without passwords or tokens, through the trusted publishing of PyPI and npm. Each needs to know this repository once:

1. **PyPI and TestPyPI.** In each, under "Your projects", "Publishing", add a pending trusted publisher: the project `flukt-rigg`, the owner `cstausland`, the repository `flukt-rigg`, the workflow `release.yml`, and the environment `pypi` (on PyPI) or `testpypi` (on TestPyPI).
2. **npm.** Publishing on npm needs the package to exist with a trusted publisher. For the first version: on npmjs.com, publish it once by hand (`npm publish build/emscripten/web --access public` after building it, logged in with `npm login`), then in the package's settings add a trusted publisher: GitHub Actions, the repository `cstausland/flukt-rigg`, the workflow `release.yml`, the environment `npm`.
3. **The environments.** In the repository's Settings, Environments: add `pypi`, `testpypi` and `npm`. Each can require an approval before it runs, as a last check.

## Releasing

1. Make sure `CHANGELOG.md` lists what a user may notice, under the version being released, with the date; and that the version in `CMakeLists.txt` is that version.
2. To try first: start the workflow Release by hand (Actions, Release, "Run workflow"). With the target `nowhere` it builds and tests the wheels on Linux, Windows and macOS for every supported Python version, the source distribution and the npm package, and publishes nothing; with `testpypi` it also publishes the Python package on TestPyPI, and `pip install -i https://test.pypi.org/simple/ flukt-rigg` then installs it.
3. To release: push the tag, `git tag v0.1.0 && git push origin v0.1.0`. The workflow checks that the tag matches the version, builds and tests everything again, and publishes on PyPI and then on npm.

The Python package builds Flukt from its release named in `cmake/Flukt.cmake`, so that release must be on GitHub; a version of Rigg should name a released Flukt, not a branch.
