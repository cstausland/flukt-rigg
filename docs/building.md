# Building Rigg

Rigg is a C++20 library with a command-line program, `rigg`, built with CMake. It needs the same compilers as Flukt (GCC 11, Clang 14, Visual Studio 2022 or newer) and CMake 3.25.

```
cmake --preset gcc            # or clang, msvc, clang-debug
cmake --build --preset gcc
ctest --preset gcc
```

The program is `build/<preset>/apps/rigg`. The tests are the unit tests (`build/<preset>/tests/rigg_tests`) and a test of the program, which runs it as a user would in `build/<preset>/tests/cli`. `cmake --install build/<preset> --prefix <folder>` installs the program.

## Flukt

Rigg uses Flukt's library to check and run the files it writes, and its tests read Flukt's examples. CMake fetches Flukt from its public repository, https://github.com/cstausland/flukt, when it configures the build. Rigg is built against a release of Flukt, `RIGG_FLUKT_VERSION` in `cmake/Flukt.cmake`: Flukt's first public release, `v0.1.0`. To try Rigg with another release, a branch or a commit, give `-DRIGG_FLUKT_VERSION=<tag, branch or commit>`.

To build against a copy of Flukt on your machine, such as a checkout you are changing, give its folder:

```
cmake --preset clang -DFETCHCONTENT_SOURCE_DIR_FLUKT=<Flukt's folder>
```

`CMakeUserPresets.json`, which is not in the repository, is a good place for such settings of one machine.

## Automated builds

`.github/workflows/ci.yml` builds and tests Rigg on GitHub. Build minutes are limited, so a push runs one job, Linux with GCC and warnings as errors. Pushes that change only documentation run nothing. Windows, and a build against Flukt's main branch instead of its release, run when started by hand (Actions, CI, "Run workflow").

Flukt's repository is public, so the builds need no access of their own to fetch it. If the release `cmake/Flukt.cmake` names is not on GitHub yet, each job says so in a warning and stops at once.
