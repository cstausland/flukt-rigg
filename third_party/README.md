# Third-party code

Each library is kept exactly as published. Its licence is in its folder.

| Folder | Library | Version | Source | Licence | Used for |
|---|---|---|---|---|---|
| `doctest` | doctest | 2.5.3 | https://github.com/doctest/doctest/releases/tag/v2.5.3 (`doctest/doctest.h`), the same file as in Flukt | MIT | The tests only |

Rigg also uses nlohmann/json, which comes with Flukt (`flukt::json`), and Flukt itself, which CMake fetches (`docs/building.md`).
