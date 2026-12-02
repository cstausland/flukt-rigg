# Contributing

Rigg is young, and what people need from it decides what comes next: which templates, which conventions, which checks. Thank you for helping.

## Issues

Issues are welcome: questions, problems, wrong conversions, templates you would like, and comparisons with other tools. A good report has:

- the version: `rigg --version`;
- the smallest design that shows the problem, with its tables;
- the command and what it printed; `rigg check --json` gives the whole picture;
- what you expected, and why.

A problem in the flight itself, rather than in the files Rigg writes, belongs to Flukt: https://github.com/cstausland/flukt.

## Pull requests

Please open an issue first and describe what you would like to change, so that we can agree on the way before you spend time on it. Then:

- keep to one subject per pull request;
- add tests: a unit test (`tests/unit`), a test of the program (`tests/cli_test.cmake`), of the Python package (`tests/python`) or of the JavaScript module (`tests/wasm`), or a check against another tool (`tests/rocketpy` shows how);
- change the documentation with the code;
- list every simplification a template makes in `docs/simplifications.md`: what it leaves out, how large the effect is, and why it is acceptable;
- note what a user may notice in `CHANGELOG.md`.

A new template is a folder of data (`docs/templates.md`): its starting files must pass Flukt's checks and fly, which the tests check for every built-in template.

Contributions are under the MIT licence, as Rigg is.

## Building and testing

```sh
cmake --preset clang            # or gcc, or msvc on Windows (presets in CMakePresets.json)
cmake --build --preset clang
ctest --preset clang
```

For the Python package and its tests:

```sh
pip install ".[test]"
pytest tests/python
```

For the JavaScript module, with the Emscripten SDK: `cmake --preset emscripten`, then build and test as above. `docs/building.md` has the details.
