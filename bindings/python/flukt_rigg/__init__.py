"""Rigg: sets up Flukt simulations from templates.

Rigg writes ordinary Flukt files from a template, converts the user's tables into them, and
says whether a file still fits its template. Flukt runs the files without Rigg.

Quick start::

    import flukt_rigg as rigg

    rigg.new("my_rocket", template="rocket.passive_axisymmetric", name="My rocket")
    rigg.import_table("my_rocket/vehicle.jsonc", "tunnel.csv", slot="cna",
                      unit="1/deg", reference_area="200 cm^2", fill=True)
    report = rigg.check("my_rocket/vehicle.jsonc", run=True)
    print(report["passed"], report["slots"])

The same as the command-line program ``rigg``, which comes with the package; docs/python.md
describes every function. Each function that takes ``templates`` adds the templates in those
folders to the built-in ones, as do the folders the environment variable RIGG_TEMPLATES names.
Problems raise :class:`Error`, with a message saying what and where.

To fly a design from Python, use Flukt's own package (``pip install "flukt-rigg[flukt]"``)::

    import flukt
    sim = flukt.Simulation.from_file("my_rocket/scenarios/launch.jsonc")
    sim.run()
"""

import os as _os

from ._flukt_rigg import Document, Error, __version__, flukt_version  # noqa: F401
from . import _flukt_rigg as _core

__all__ = ["Document", "Error", "__version__", "flukt_version", "templates", "template", "new", "check",
           "adopt", "update", "import_table", "import_sounding", "import_plates", "fill", "unfill", "add", "remove", "inputs", "example_inputs",
           "generate"]


def _folders(templates):
    if templates is None:
        return []
    if isinstance(templates, (str, _os.PathLike)):
        templates = [templates]
    return [_os.fspath(t) for t in templates]


def templates(templates=None):
    """The templates: a list of {"name", "version", "title", "origin"}."""
    return _core.templates(_folders(templates))


def template(name, templates=None):
    """What a template asks for: its name, version, title, description, starting scenarios,
    slots (each with its title, description, unit, inputs, place in the vehicle file, kind and
    whether it is required) and rules."""
    return _core.template(name, _folders(templates))


def new(folder, template, name=None, overwrite=False, templates=None):
    """Writes a template's starting files into `folder`: a vehicle file, its scenarios and its
    tables. `name` is the vehicle's name. Refuses to replace files that are there already,
    unless `overwrite`. Returns the paths written."""
    return _core.new(_os.fspath(folder), template, name or "", overwrite, _folders(templates))


def check(path, run=False, flukt=True, templates=None):
    """Opens a vehicle file or a scenario and says what Rigg understands of it, as a dictionary
    (docs/user_guide.md, "The report as JSON"): whether Flukt accepts it (`flukt`), its template,
    whether it fits it (`fits`) and why not (`problems`), how each slot is filled (`slots`), and
    for a file without Rigg's extension the templates it fits. `run` also runs a scenario, or a
    vehicle file's check cases and its template's scenarios; `flukt=False` leaves Flukt out.
    `report["passed"]` says whether all is well."""
    return _core.check(_os.fspath(path), run, flukt, _folders(templates))


def adopt(path, template, templates=None):
    """Marks a vehicle file written by hand as made from `template`, by adding the extension
    flukt.rigg; nothing else in it changes. Raises Error, saying why, if it does not fit."""
    _core.adopt(_os.fspath(path), template, _folders(templates))


def update(path, templates=None):
    """Updates a vehicle file made with an older version of its template to the template's
    latest version, changing only the places the template's updates name (docs/templates.md,
    "Versions"). Raises Error, saying why, if it cannot; nothing is written then. Returns
    {"from", "to", "changes"}."""
    return _core.update(_os.fspath(path), _folders(templates))


def import_table(vehicle, table, slot, *, inputs=None, factor=None, id=None, column=None, input_column=None,
                 unit=None, input_unit=None, negate=None, reference_area=None, reference_length=None,
                 reference_span=None, reference_chord=None, per=None, origin=None, forward=False,
                 out_of_range="clamp", place="automatic", overwrite=False, fill=False, phase=None, profile=None,
                 mode=None, templates=None):
    """Converts the table in the CSV file `table` from the convention it is given in to the
    template's, and adds it to the vehicle file under its ID (docs/templates.md, "Importing
    tables").

    - `inputs`: the variables the table is over, in the order of its axes, for a slot whose
      tables may be over any of its inputs ("aero.mach", or "mach" for short); from the
      columns' names if not given. A table of two inputs is a grid or columns, of more columns.
    - `factor`: for a term of a sum of terms, the template's factor that multiplies the table
      ("q_hat", "elevator").
    - `id`: the table's ID; from the file's name if not given.
    - `column`, `input_column`: the columns to read (the column named like the slot, or the second
      of two; and the first).
    - `unit`, `input_unit`: the values' unit and the input's, as Flukt writes units ("1/deg",
      "mm", "lbf", "ms"); for several inputs, `input_unit` gives each input's by name
      ({"alpha": "deg"}).
    - `negate`: the inputs, and the factor, whose sign the table has the other way round
      (["aileron"]).
    - `reference_area`, `reference_length`, `reference_span`, `reference_chord`: the reference
      the coefficients were given for, in m^2 and m, or as text with a unit ("200 cm^2").
    - `per`: "L/V" for damping per omega L / V instead of L / (2 V).
    - `origin`, `forward`: positions are measured from a point `origin` aft of the vehicle's
      reference point (m, or text with a unit), and forward from it if `forward`.
    - `out_of_range`: Flukt's "clamp", "linear" or "error".
    - `place`: "automatic" (in the vehicle file up to ten points, else in data/<id>.csv, or
      data/<id>.json beyond two inputs), "inline" or "file".
    - `overwrite`: replace a table of the same ID.
    - `fill`: also fill the slot with the table, or add its term to the sum; in a `phase` (of
      every profile with one of that name, or of `profile`) or a `mode` if given.

    Returns {"id", "file", "points", "input", "input_min", "input_max", "inputs" (a list of
    {"input", "min", "max"}), "term" (for a term of a sum), "conversions", "filled": {"places",
    "changes"}}."""
    options = {"slot": slot, "inputs": inputs, "factor": factor, "id": id, "column": column,
               "input_column": input_column, "unit": unit, "input_unit": input_unit, "negate": negate,
               "reference_area": reference_area, "reference_length": reference_length,
               "reference_span": reference_span, "reference_chord": reference_chord, "per": per, "origin": origin,
               "forward": forward, "out_of_range": out_of_range, "place": place, "overwrite": overwrite,
               "fill": fill, "phase": phase, "profile": profile, "mode": mode}
    return _core.import_table(_os.fspath(vehicle), _os.fspath(table), options, _folders(templates))


def import_sounding(scenario, sounding, *, id=None, columns=None, units=None, geopotential=False,
                    place="automatic", overwrite=False):
    """Puts the sounding in the CSV file `sounding` into the scenario: the wind and the air over
    the altitude at one place (docs/user_guide.md, "Importing a sounding"). The sounding has a
    column of heights and the wind's speed and direction (where it blows from) or its north and
    east parts, and if it has them, the air's pressure and temperature. The wind becomes the
    scenario's variables wind_north and wind_east, which Flukt's ned wind reads; the air its
    variables sounding_pressure and sounding_temperature, joined to the US Standard Atmosphere
    1976 above the sounding's top, which Flukt's custom atmosphere reads.

    - `id`: the start of the names of the tables' files, data/<id>_wind_north.csv and the
      others; from the sounding file's name if not given.
    - `columns`: the column of each quantity, where the headings do not say:
      {"height": "Z", "speed": "FF"}. The quantities are "height", "pressure", "temperature",
      "speed", "direction", "north" and "east".
    - `units`: the unit of each quantity, as Flukt writes units, where the headings do not say:
      {"height": "ft", "pressure": "hPa", "temperature": "degC", "speed": "kt"}. Otherwise SI,
      and degrees for the direction.
    - `geopotential`: the heights are geopotential; Rigg converts them to geometric altitudes.
    - `place`: "automatic" (in the scenario up to ten points, else in files beside it),
      "inline" or "file".
    - `overwrite`: replace the tables' files if they are there with other tables.

    Returns {"id", "points", "bottom", "top", "wind", "air", "columns", "variables", "files",
    "conversions", "changes", "notes"}."""
    options = {"id": id, "columns": columns, "units": units, "geopotential": geopotential, "place": place,
               "overwrite": overwrite}
    return _core.import_sounding(_os.fspath(scenario), _os.fspath(sounding), options)


def import_plates(vehicle, plates, *, model="surfaces", unit=None, origin=None):
    """Puts the plates in the CSV file `plates` into the vehicle file's plates model, replacing
    its plates: a vehicle's surfaces, as Flukt's plates model takes them (docs/templates.md,
    "spacecraft.satellite"). The file has a line of headings and a line for each plate: its
    area, its outward normal (normal_x, normal_y, normal_z) and, if given, its position
    (position_x, position_y, position_z), the fractions of light it reflects like a mirror
    (specular) and diffusely (diffuse), and its drag coefficient (drag_coefficient). A heading
    may give its unit, as "area (cm^2)".

    - `model`: the plates model the plates go into.
    - `unit`: the positions' unit, and the areas' in its square, as Flukt writes units ("mm"),
      where the headings give none. Otherwise metres.
    - `origin`: where the file's positions are measured from, [x, y, z] in `unit`, in the body
      axes from the body's reference point.

    Returns {"model", "plates", "area", "columns", "conversions", "notes"}."""
    options = {"model": model, "unit": unit, "origin": None if origin is None else [float(x) for x in origin]}
    return _core.import_plates(_os.fspath(vehicle), _os.fspath(plates), options)


def fill(vehicle, slot, value, *, phase=None, profile=None, mode=None, templates=None):
    """Fills a slot with `value`: a table's ID among the vehicle's variables, a variable's name, a
    number, or {"value": ..., "unit": ...}. In the setup, or in a `phase` (of every profile with
    one of that name, or of `profile`) or a `mode`. Returns {"places", "changes"}."""
    return _core.fill(_os.fspath(vehicle), slot, value, {"phase": phase, "profile": profile, "mode": mode},
                      _folders(templates))


def unfill(vehicle, slot, *, phase=None, profile=None, mode=None, templates=None):
    """Removes a phase's or a mode's own filling of a slot, so that the setup's holds there.
    Returns {"places", "changes"}."""
    return _core.unfill(_os.fspath(vehicle), slot, {"phase": phase, "profile": profile, "mode": mode},
                        _folders(templates))


def add(vehicle, member, name, *, kind=None, choices=None, templates=None):
    """Adds a member called `name` to one of the template's lists, such as a contact point of an
    aircraft (add("vehicle.jsonc", "contact", "tail_skid", kind="skid")), with its slots, named
    <name>_<slot>, at their starting values. `kind` is one of the list's kinds, its default if
    not given; `choices` makes the choices its kind offers ({"brake": "left", "retracts":
    "yes"}). Raises Error, saying why, if it cannot; nothing is written then. Returns {"list",
    "name", "kind", "places", "slots"}."""
    options = {"choices": dict(choices or {})}
    if kind is not None:
        options["kind"] = kind
    return _core.add(_os.fspath(vehicle), member, name, options, _folders(templates))


def remove(vehicle, member, name, templates=None):
    """Takes the member called `name` out of one of the template's lists, with its slots.
    Returns {"list", "name", "kind", "places", "slots"}."""
    return _core.remove(_os.fspath(vehicle), member, name, _folders(templates))


def inputs(path, templates=None):
    """What the vehicle file's inputs for the template's methods describe (docs/methods.md): for
    each method, whether the inputs are complete for it ("ready", or "missing" saying what is
    not) and whether what it made is up to date ("generated"); and a summary of the rocket."""
    return _core.inputs(_os.fspath(path), _folders(templates))


def example_inputs(path, overwrite=False, templates=None):
    """Writes the template's example inputs into the vehicle file, and the files they name (a
    motor file) beside it. Raises Error if the file has inputs already, unless `overwrite`.
    Returns the paths written."""
    return _core.example_inputs(_os.fspath(path), overwrite, _folders(templates))


def generate(path, methods=None, slots=None, force=False, templates=None):
    """Runs the template's methods on the vehicle file's inputs and fills the slots with what they
    give (docs/methods.md): all of them, or the `methods` named. A slot that holds a table of
    your own is left as it is, unless `slots` names it. `force` also replaces variables and files
    that rigg generate did not make, or that were changed since. Raises Error, saying why, if it
    cannot; nothing is written then. Returns {"methods", "variables", "files", "filled",
    "changes", "left"}."""
    return _core.generate(_os.fspath(path), list(methods or []), list(slots or []), force, _folders(templates))
