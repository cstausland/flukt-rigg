"""python -m flukt_rigg: the command-line program rigg, which comes with the package.

    python -m flukt_rigg templates
    python -m flukt_rigg check my_rocket/vehicle.jsonc

The same as running `rigg`, for when the folder of the environment's programs is not on the
path.
"""

import os
import shutil
import subprocess
import sys
import sysconfig


def program():
    """The rigg program installed with this package."""
    name = "rigg.exe" if os.name == "nt" else "rigg"
    for scheme in (None, f"{os.name}_user"):
        try:
            folder = sysconfig.get_path("scripts", scheme) if scheme else sysconfig.get_path("scripts")
        except KeyError:
            continue
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            return path
    return shutil.which("rigg")


def main(argv):
    path = program()
    if path is None:
        sys.stderr.write("flukt_rigg: the program rigg is not installed with this package\n")
        return 2
    return subprocess.call([path, *argv])


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
