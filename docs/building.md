# Building Rigg

Rigg is a C++20 library with a command-line program, `rigg`, built with CMake. It needs the same compilers as Flukt (GCC 11, Clang 14, Visual Studio 2022 or newer) and CMake 3.25.

```
cmake --preset gcc            # or clang, msvc, clang-debug
cmake --build --preset gcc
ctest --preset gcc
```

The program is `build/<preset>/apps/rigg`. The tests are the unit tests (`build/<preset>/tests/rigg_tests`) and a test of the program, which runs it as a user would in `build/<preset>/tests/cli`. `cmake --install build/<preset> --prefix <folder>` installs the program.

## Flukt

Rigg uses Flukt's library to check and run the files it writes, and its tests read Flukt's examples. CMake fetches Flukt from its repository when it configures the build. Flukt has no release yet, so Rigg is built against a fixed commit of Flukt's main branch, `RIGG_FLUKT_COMMIT` in `cmake/Flukt.cmake`. Once Flukt tags releases, Rigg will name one instead. To try Rigg with another commit, give `-DRIGG_FLUKT_COMMIT=<commit or branch>`.

To build against a copy of Flukt on your machine, such as a checkout beside Rigg's, give its folder:

```
cmake --preset clang -DFETCHCONTENT_SOURCE_DIR_FLUKT=../FRIBS2
```

`CMakeUserPresets.json`, which is not in the repository, is a good place for such settings of one machine.

Flukt's repository is private for now, so fetching it needs access to it: on your machine, Git's own login to GitHub; in the automated builds, a token (below).

## Automated builds

`.github/workflows/ci.yml` builds and tests Rigg on GitHub. Build minutes are limited, so a push runs one job, Linux with GCC and warnings as errors. Pushes that change only documentation run nothing. Windows, and a build against Flukt's main branch instead of the fixed commit, run when started by hand (Actions, CI, "Run workflow").

The builds fetch Flukt with the secret `FLUKT_TOKEN`. To set it up:

1. On GitHub, Settings, Developer settings, Personal access tokens, Fine-grained tokens: generate a token with access to the repository `cstausland/FRIBS2` only, and the permission Contents: read-only. Give it an expiry date you will notice.
2. In the repository `cstausland/flukt-rigg`: Settings, Secrets and variables, Actions, New repository secret, named `FLUKT_TOKEN`, with the token as its value.

Without the secret, each job says so in a warning and stops at once.
