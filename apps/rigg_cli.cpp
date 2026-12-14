// The command-line program: lists templates, writes new designs from them, and checks and
// adopts Flukt files (docs/user_guide.md).

#include <rigg/rigg.hpp>

#include <flukt/core/error.hpp>
#include <flukt/core/units.hpp>
#include <flukt/version.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using rigg::json;

constexpr int exit_ok = 0;
constexpr int exit_failed = 1;
constexpr int exit_usage = 2;

void usage(std::FILE* out) {
    std::fprintf(out,
                 "Rigg %s sets up Flukt simulations from templates.\n"
                 "\n"
                 "Usage:\n"
                 "  Every command takes --templates <folder> (as often as needed) to add the\n"
                 "  templates in a folder to the built-in ones. The environment variable\n"
                 "  RIGG_TEMPLATES can name such folders too, separated by '%c'.\n"
                 "  rigg templates [--json]\n"
                 "      Lists the templates.\n"
                 "  rigg template <name> [--json]\n"
                 "      Shows what a template asks for: its slots, its starting scenarios and\n"
                 "      the methods that can compute its slots.\n"
                 "  rigg new <folder> --template <name> [--name <text>] [--overwrite]\n"
                 "      Writes the template's starting files into the folder: a vehicle file,\n"
                 "      its scenarios and its tables. --name gives the vehicle's name.\n"
                 "  rigg check <vehicle file or scenario> [--run] [--no-flukt] [--json]\n"
                 "      Says whether Flukt accepts the file, whether the vehicle fits its\n"
                 "      template, and how each slot is filled. For a file without Rigg's\n"
                 "      extension, it says which templates the file fits. --run also runs a\n"
                 "      scenario, or a vehicle file's check cases; --no-flukt leaves Flukt out.\n"
                 "  rigg update <vehicle file> [--json]\n"
                 "      Updates a vehicle file made with an older version of its template to the\n"
                 "      latest, changing only the places the template's updates name.\n"
                 "  rigg adopt <vehicle file> --template <name>\n"
                 "      Marks a vehicle file written by hand as made from a template it fits,\n"
                 "      by adding the extension flukt.rigg. Nothing else in it changes.\n"
                 "  rigg import <vehicle file> <table file> --slot <slot> [--inputs <name>,...]\n"
                 "              [--factor <name>] [--id <id>] [--column <name>] [--input-column <name>]\n"
                 "              [--unit <unit>] [--input-unit <unit> | <input>=<unit>,...]\n"
                 "              [--negate <name>,...] [--reference-area <area>]\n"
                 "              [--reference-length | --reference-span | --reference-chord <length>]\n"
                 "              [--per L/V] [--origin <length>] [--forward]\n"
                 "              [--out-of-range clamp|linear|error] [--inline | --file] [--overwrite]\n"
                 "              [--fill [--phase <name> [--profile <name>] | --mode <name>]]\n"
                 "      Converts a table (CSV) from the convention it is given in to the\n"
                 "      template's, and adds it to the vehicle file under its ID (from the file's\n"
                 "      name if not given): in the file if it has at most ten points, else in\n"
                 "      data/<id>.csv (data/<id>.json beyond two inputs) beside it. A table of\n"
                 "      two inputs is a grid or columns, of more columns; --inputs names them,\n"
                 "      if the columns do not. For a sum of terms, the table is a term, which\n"
                 "      --factor multiplies (a rate, or a control for a derivative). --unit is the\n"
                 "      values' unit (1/deg, mm, lbf), --input-unit the inputs' (alpha=deg);\n"
                 "      --negate the inputs or the factor whose sign is the other way round;\n"
                 "      --reference-area and the lengths the reference of coefficients\n"
                 "      (\"127 cm^2\"); --per L/V damping per omega L/V instead of L/(2V);\n"
                 "      --origin and --forward where positions are measured from, as a distance\n"
                 "      aft of the vehicle's reference point, and whether forward. --fill also\n"
                 "      fills the slot with it, or adds the term to the sum. See templates.md,\n"
                 "      \"Importing tables\".\n"
                 "  rigg import <scenario> <sounding file> [--id <id>] [--column <quantity>=<name>,...]\n"
                 "              [--unit <quantity>=<unit>,...] [--geopotential] [--inline | --file] [--overwrite]\n"
                 "      Puts a sounding (CSV) into a scenario: the wind's speed and direction, or its\n"
                 "      north and east parts, and the air's pressure and temperature, against the\n"
                 "      height. The wind becomes Flukt's ned wind of tables of the altitude, the air\n"
                 "      its custom atmosphere, with the standard atmosphere above the sounding's top.\n"
                 "      The quantities are height, pressure, temperature, speed, direction, north and\n"
                 "      east: --column names their columns where the headings do not say, --unit\n"
                 "      their units (speed=kt,pressure=hPa,temperature=degC). --geopotential: the\n"
                 "      heights are geopotential. See the user guide, \"Importing a sounding\".\n"
                 "  rigg import <vehicle file> <plates file> --plates [--model <name>] [--unit <unit>]\n"
                 "              [--origin <x>,<y>,<z>] [--json]\n"
                 "      Puts a vehicle's surfaces (CSV, a plate a line) into a plates model,\n"
                 "      \"surfaces\" or the one --model names, replacing its plates: each plate's\n"
                 "      area, normal_x, normal_y and normal_z, and position_x, position_y,\n"
                 "      position_z, specular, diffuse and drag_coefficient if given. --unit is\n"
                 "      the positions' unit, and the areas' in its square, where the headings\n"
                 "      give none (\"area (cm^2)\"); --origin where the file's positions are\n"
                 "      measured from, in the body axes from the body's reference point.\n"
                 "  rigg fill <vehicle file> <slot> <table ID or number>\n"
                 "            [--phase <name> [--profile <name>] | --mode <name>]\n"
                 "  rigg fill <vehicle file> <slot> --reset (--phase <name> [--profile <name>] | --mode <name>)\n"
                 "      Fills a slot with a table or a number, which may have its unit (\"300\n"
                 "      ft^2\"): in the setup, or in a phase (of every profile that has one of\n"
                 "      that name, or of one) or a mode. --reset removes a phase's or a mode's\n"
                 "      own filling, so that the setup's holds.\n"
                 "  rigg add <vehicle file> <member> <name> [--kind <kind>]\n"
                 "           [--choose <option>=<choice>,...] [--json]\n"
                 "      Adds a member to one of the template's lists, such as a contact point of an\n"
                 "      aircraft (rigg add vehicle.jsonc contact tail_skid --kind skid), with its\n"
                 "      slots, named <name>_<slot>. --choose makes the choices its kind offers\n"
                 "      (--choose brake=left,retracts=yes, or --choose once for each); rigg\n"
                 "      template shows them.\n"
                 "  rigg remove <vehicle file> <member> <name> [--json]\n"
                 "      Takes a member of a list out, with its slots.\n"
                 "  rigg inputs <vehicle file> [--example [--overwrite]] [--json]\n"
                 "      Shows what the inputs of the template's methods describe, and whether\n"
                 "      they are complete for each method. --example writes the template's\n"
                 "      example inputs into the vehicle file, with the files they name.\n"
                 "  rigg generate <vehicle file> [--method <name>[,<name>...]]\n"
                 "                [--slots <slot>[,<slot>...]] [--force] [--json]\n"
                 "      Runs the template's methods on the vehicle file's inputs (docs/methods.md)\n"
                 "      and fills the slots with what they give. A slot that holds a table of\n"
                 "      your own is left as it is unless --slots names it; --force also\n"
                 "      replaces variables and files that rigg generate did not make.\n"
                 "  rigg --version\n"
                 "\n"
                 "Exit status: 0 if all is well, 1 if a check fails or an error occurs, 2 for a\n"
                 "wrong command.\n",
                 std::string(rigg::version()).c_str(),
#ifdef _WIN32
                 ';'
#else
                 ':'
#endif
    );
}

class UsageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Options that take a value, and options that are flags.
const std::vector<std::string_view> value_options{
    "--templates", "--template", "--name", "--slot", "--id", "--column", "--input-column", "--unit",
    "--input-unit", "--reference-area", "--reference-length", "--reference-span", "--reference-chord", "--per",
    "--origin", "--out-of-range", "--inputs", "--factor", "--negate",
    "--phase", "--profile", "--mode", "--method", "--slots", "--kind", "--choose", "--model"};
// Options that take a list, separated by commas, which may also be given more than once: each
// time adds to the list. Any other option given twice is an error.
const std::vector<std::string_view> list_options{"--inputs", "--input-unit", "--negate", "--method", "--slots", "--choose"};
const std::vector<std::string_view> flag_options{"--json", "--run", "--no-flukt", "--overwrite", "--forward",
                                                 "--inline", "--file", "--fill", "--reset", "--example", "--force",
                                                 "--geopotential", "--plates"};

struct Args {
    std::string command;
    std::vector<std::string> positional;
    std::vector<std::string> template_folders;
    std::map<std::string, std::string> values;
    std::set<std::string> flags;
    std::vector<std::string> options;  // The options given, to check they suit the command.

    [[nodiscard]] std::string value(const std::string& name) const {
        const auto it = values.find(name);
        return it == values.end() ? std::string() : it->second;
    }
    [[nodiscard]] bool has(const std::string& name) const { return values.count(name) > 0; }
    [[nodiscard]] bool flag(const std::string& name) const { return flags.count(name) > 0; }
};

Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--version") {
            a.command = "--version";
        } else if (arg == "--help" || arg == "-h") {
            a.command = "help";
        } else if (std::find(value_options.begin(), value_options.end(), arg) != value_options.end()) {
            if (i + 1 >= argc) {
                throw UsageError(arg + " needs a value");
            }
            a.options.push_back(arg);
            if (arg == "--templates") {
                a.template_folders.push_back(argv[++i]);
            } else if (!a.values.contains(arg)) {
                a.values[arg] = argv[++i];
            } else if (std::find(list_options.begin(), list_options.end(), arg) != list_options.end()) {
                a.values[arg] += "," + std::string(argv[++i]);
            } else {
                throw UsageError(arg + " is given twice");
            }
        } else if (std::find(flag_options.begin(), flag_options.end(), arg) != flag_options.end()) {
            a.options.push_back(arg);
            a.flags.insert(arg);
        } else if (arg.rfind("--", 0) == 0) {
            throw UsageError("unknown option " + arg);
        } else if (a.command.empty()) {
            a.command = arg;
        } else {
            a.positional.push_back(arg);
        }
    }
    return a;
}

void allow(const Args& a, std::initializer_list<std::string_view> allowed, std::size_t positional,
           std::size_t most = 0) {
    for (const std::string& option : a.options) {
        if (option != "--templates" && std::find(allowed.begin(), allowed.end(), option) == allowed.end()) {
            throw UsageError("rigg " + a.command + " does not take " + option);
        }
    }
    most = std::max(most, positional);
    if (a.positional.size() < positional || a.positional.size() > most) {
        throw UsageError("rigg " + a.command + " takes " +
                         (most == 0       ? std::string("no file")
                          : most == 1     ? std::string("one file or folder")
                                          : std::to_string(positional) + (most > positional ? " or " + std::to_string(most) : "") +
                                                " arguments; rigg --help shows them"));
    }
}

/// Names separated by commas: "aero.alpha,elevator".
std::vector<std::string> names(const std::string& text) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size() && !text.empty()) {
        const std::size_t comma = std::min(text.find(',', start), text.size());
        std::string name = text.substr(start, comma - start);
        name.erase(0, name.find_first_not_of(' '));
        name.erase(name.find_last_not_of(' ') + 1);
        if (!name.empty()) {
            out.push_back(name);
        }
        start = comma + 1;
    }
    return out;
}

/// A quantity given to an option as "<number> [unit]", in `si`.
double quantity(const std::string& option, const std::string& text, const std::string& si,
                const std::string& default_unit) {
    try {
        return rigg::parse_quantity(text, si, default_unit, option);
    } catch (const rigg::Error& e) {
        throw UsageError(e.what());
    }
}

rigg::Catalogue catalogue(const Args& a, const rigg::Files& files) {
    return rigg::Catalogue::load(a.template_folders, files);
}

std::string pad(std::string s, std::size_t width) {
    if (s.size() < width) {
        s.append(width - s.size(), ' ');
    }
    return s;
}

std::string number(double x) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.6g", x);
    return buffer;
}

std::string str(const json& j, const char* key) {
    return j.contains(key) && j.at(key).is_string() ? j.at(key).get<std::string>() : std::string();
}

int command_templates(const Args& a, const rigg::Files& files) {
    allow(a, {"--json"}, 0);
    const rigg::Catalogue c = catalogue(a, files);
    if (a.flag("--json")) {
        json out = json::array();
        for (const rigg::Template& t : c.templates()) {
            out.push_back({{"name", t.name}, {"version", t.version}, {"title", t.title}, {"origin", t.origin}});
        }
        std::printf("%s\n", out.dump(2).c_str());
        return exit_ok;
    }
    std::size_t width = 0;
    for (const rigg::Template& t : c.templates()) {
        width = std::max(width, t.name.size());
    }
    for (const rigg::Template& t : c.templates()) {
        std::printf("%s  version %d  %s%s\n", pad(t.name, width).c_str(), t.version, t.title.c_str(),
                    t.origin == "built in" ? "" : (" (" + t.origin + ")").c_str());
    }
    return exit_ok;
}

int command_template(const Args& a, const rigg::Files& files) {
    allow(a, {"--json"}, 1);
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::Template& t = c.get(a.positional[0]);
    if (a.flag("--json")) {
        std::printf("%s\n", t.describe().dump(2).c_str());
        return exit_ok;
    }
    std::printf("%s, version %d: %s\n", t.name.c_str(), t.version, t.title.c_str());
    if (!t.description.empty()) {
        std::printf("%s\n", t.description.c_str());
    }
    std::printf("\nSlots, filled in the vehicle file:\n");
    std::size_t width = 0;
    std::size_t unit_width = 0;
    std::size_t over_width = 0;
    std::vector<std::string> overs;
    // The inputs of the sums' terms, listed once below the slots for each set of them.
    std::vector<std::vector<std::string>> term_inputs;
    for (const rigg::Slot& s : t.slots) {
        std::string over = "a single value";
        if (!s.terms.empty()) {
            over = "a sum of " + s.terms + " terms";
            if (std::find(term_inputs.begin(), term_inputs.end(), s.inputs) == term_inputs.end()) {
                term_inputs.push_back(s.inputs);
            }
        } else if (!s.inputs.empty()) {
            over = s.any_inputs ? "over any of" : "over";
            for (std::size_t i = 0; i < s.inputs.size(); ++i) {
                over += (i == 0 ? " " : ", ") + s.inputs[i];
            }
        }
        overs.push_back(over);
        width = std::max(width, s.name.size());
        unit_width = std::max(unit_width, s.unit.size());
        over_width = std::max(over_width, over.size());
    }
    for (std::size_t i = 0; i < t.slots.size(); ++i) {
        const rigg::Slot& s = t.slots[i];
        std::printf("  %s  %s  %s  %s\n", pad(s.name, width).c_str(), pad(s.unit, unit_width).c_str(),
                    pad(overs[i], over_width).c_str(), s.title.c_str());
    }
    for (const std::vector<std::string>& inputs : term_inputs) {
        std::string names;
        for (std::size_t i = 0; i < inputs.size(); ++i) {
            names += (i == 0 ? "" : ", ") + inputs[i];
        }
        std::printf("The terms' tables may be over any of %s.\n", names.c_str());
    }
    if (!t.factors.empty()) {
        std::size_t factor_width = 0;
        for (const rigg::Factor& f : t.factors) {
            factor_width = std::max(factor_width, f.name.size());
        }
        std::printf("Factors of terms, which a term's table is per:\n");
        for (const rigg::Factor& f : t.factors) {
            std::printf("  %s  %s  %s\n", pad(f.name, factor_width).c_str(), pad(f.unit, 3).c_str(), f.title.c_str());
        }
    }
    for (const rigg::TemplateList& l : t.lists) {
        std::printf("\n%s (rigg add <vehicle file> %s <name>, and rigg remove): %s\n", l.title.c_str(), l.member.c_str(),
                    l.description.c_str());
        const auto print_slots = [&](const std::vector<rigg::Slot>& slots) {
            std::size_t w = 0;
            std::size_t u = 0;
            for (const rigg::Slot& s : slots) {
                w = std::max(w, s.name.size() + 7);
                u = std::max(u, s.unit.size());
            }
            for (const rigg::Slot& s : slots) {
                std::printf("    %s  %s  %s\n", pad("<name>_" + s.name, w).c_str(), pad(s.unit, u).c_str(), s.title.c_str());
            }
        };
        if (!l.slots.empty()) {
            std::printf("  Slots of each %s:\n", l.member.c_str());
            print_slots(l.slots);
        }
        for (const rigg::ListKind& k : l.kinds) {
            std::printf("  --kind %s%s: %s\n", k.name.c_str(), k.name == l.default_kind ? " (the default)" : "", k.title.c_str());
            if (!k.slots.empty()) {
                std::printf("  Its own slots:\n");
                print_slots(k.slots);
            }
            for (const rigg::ListOption& o : k.options) {
                std::string choices;
                for (std::size_t i = 0; i < o.choices.size(); ++i) {
                    choices += (i == 0 ? "" : i + 1 == o.choices.size() ? " or " : ", ") + o.choices[i].first;
                }
                std::printf("  --choose %s=<choice>: %s, %s (%s by default)\n", o.name.c_str(), o.title.c_str(), choices.c_str(),
                            o.default_choice.c_str());
            }
            if (!k.phases.add.empty()) {
                std::string names;
                const std::vector<std::string> phases = k.phase_names("<name>");
                for (std::size_t i = 0; i < phases.size(); ++i) {
                    names += (i == 0 ? "" : i + 1 == phases.size() ? " and " : ", ") + phases[i];
                }
                std::string profiles;
                for (std::size_t i = 0; i < k.phases.profiles.size(); ++i) {
                    profiles += (i == 0 ? "" : i + 1 == k.phases.profiles.size() ? " and " : ", ") + k.phases.profiles[i];
                }
                std::printf("  Its phases: %s, in the profile%s %s%s\n", names.c_str(), k.phases.profiles.size() == 1 ? "" : "s",
                            profiles.c_str(), k.phases.before.empty() ? "" : (", before " + k.phases.before).c_str());
            }
        }
    }
    std::printf("\nStarting files: %zu, with the vehicle file %s\n", t.files.size() - t.example_files.size(),
                t.vehicle.c_str());
    if (!t.scenarios.empty()) {
        std::printf("Starting scenarios:\n");
        std::size_t name_width = 0;
        std::size_t file_width = 0;
        for (const rigg::StartingScenario& s : t.scenarios) {
            name_width = std::max(name_width, s.name.size());
            file_width = std::max(file_width, s.file.size());
        }
        for (const rigg::StartingScenario& s : t.scenarios) {
            std::printf("  %s  %s  %s\n", pad(s.name, name_width).c_str(), pad(s.file, file_width).c_str(),
                        s.description.c_str());
        }
    }
    if (!t.methods.empty()) {
        std::size_t method_width = 0;
        for (const rigg::TemplateMethod& m : t.methods) {
            method_width = std::max(method_width, m.name.size());
        }
        std::printf("Methods (docs/methods.md):\n");
        for (const rigg::TemplateMethod& m : t.methods) {
            std::vector<std::string> slots;
            for (const rigg::MethodFill& f : m.fills) {
                if (std::find(slots.begin(), slots.end(), f.slot) == slots.end()) {
                    slots.push_back(f.slot);
                }
            }
            std::string list;
            for (std::size_t i = 0; i < slots.size(); ++i) {
                list += (i == 0 ? "" : i + 1 == slots.size() ? " and " : ", ") + slots[i];
            }
            std::printf("  %s  %s, for %s\n", pad(m.name, method_width).c_str(), m.title.c_str(), list.c_str());
        }
    }
    std::printf("\nrigg template %s --json gives the slots' descriptions, the methods and the rules.\n",
                t.name.c_str());
    return exit_ok;
}

int command_new(const Args& a, rigg::Files& files) {
    allow(a, {"--template", "--name", "--overwrite"}, 1);
    if (a.value("--template").empty()) {
        throw UsageError("rigg new needs --template <name> (rigg templates lists them)");
    }
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::Template& t = c.get(a.value("--template"));
    const std::string folder = a.positional[0];
    const std::vector<std::string> written =
        rigg::create(t, folder, files, rigg::NewOptions{.name = a.value("--name"), .overwrite = a.flag("--overwrite")});
    std::printf("Wrote %zu files from the template %s:\n", written.size(), t.name.c_str());
    for (const std::string& path : written) {
        std::printf("  %s\n", path.c_str());
    }
    const std::string vehicle = rigg::join_path(folder, t.vehicle);
    std::printf("\nFill the slots with your own numbers and tables (rigg template %s lists them), then:\n", t.name.c_str());
    std::printf("  rigg check %s\n", vehicle.c_str());
    for (const rigg::StartingScenario& s : t.scenarios) {
        std::printf("  flukt run %s\n", rigg::join_path(folder, s.file).c_str());
    }
    return exit_ok;
}

std::string describe_fill(const json& s) {
    const std::string kind = str(s, "kind");
    const std::string table = str(s, "table");
    const std::string file = str(s, "file");
    const std::string in_file = file.empty() ? "" : " (" + file + ")";
    if (kind == "table") {
        return "table " + table + in_file;
    }
    if (kind == "inline_table") {
        return "a table written in place" + in_file;
    }
    if (kind == "number") {
        return table.empty() ? "a number" : "the number " + table;
    }
    if (kind == "expression") {
        return table.empty() ? "an expression" : "the variable " + table;
    }
    if (kind == "missing") {
        return "not filled";
    }
    if (kind == "removed") {
        return "removed";
    }
    if (kind == "sum") {
        if (!s.contains("terms") || s.at("terms").empty()) {
            return "a sum of no terms (zero)";
        }
        std::string out = "a sum of " + std::to_string(s.at("terms").size()) + " terms";
        for (const json& term : s.at("terms")) {
            const std::string term_kind = str(term, "kind");
            const std::string term_file = str(term, "file");
            out += "\n      " + str(term, "term") + ": " +
                   (term_kind == "table"          ? (term_file.empty() ? std::string("a table") : "a table in " + term_file)
                    : term_kind == "inline_table" ? std::string("a table written in place")
                    : term_kind == "number"       ? std::string("a number")
                    : term_kind == "expression"   ? std::string("an expression, which Rigg does not check")
                                                  : std::string("a term Rigg cannot read, which it does not check"));
        }
        return out;
    }
    return "another kind of variable";
}

void print_problems(const char* heading, const json& problems) {
    if (problems.empty()) {
        return;
    }
    std::printf("%s\n", heading);
    for (const json& p : problems) {
        const std::string where = str(p, "where");
        std::printf("  %s%s\n", where.empty() ? "" : (where + ": ").c_str(), str(p, "message").c_str());
    }
}

void print_flukt(const json& f) {
    if (f.value("passed", false)) {
        std::string line = "Flukt: accepts it";
        if (f.contains("checks")) {
            const std::size_t n = f.at("checks").size();
            const bool ran = std::any_of(f.at("checks").begin(), f.at("checks").end(),
                                         [](const json& c) { return c.value("ran", false); });
            if (n > 0) {
                line += "; its " + std::to_string(n) + (n == 1 ? " check case " : " check cases ") +
                        (ran ? (n == 1 ? "passes" : "pass") : "can be set up");
            }
        }
        if (f.value("ran", false)) {
            line += "; it ran to " + number(f.value("end_time", 0.0)) + " s";
            if (!str(f, "end").empty()) {
                line += " (" + str(f, "end") + ")";
            }
        }
        for (const json& s : f.value("scenarios", json::array())) {
            line += s.value("ran", false)
                        ? "; the template's scenario " + str(s, "name") + " flies it to " + number(s.value("end_time", 0.0)) + " s"
                        : "; the template's scenario " + str(s, "name") + " sets it up";
        }
        std::printf("%s\n", line.c_str());
        return;
    }
    const std::string where = str(f, "where");
    if (!str(f, "message").empty()) {
        std::printf("Flukt: does not accept it: %s%s\n", where.empty() ? "" : (where + ": ").c_str(),
                    str(f, "message").c_str());
    } else {
        std::printf("Flukt: does not accept it\n");
    }
    for (const json& s : f.value("scenarios", json::array())) {
        if (!s.value("passed", false)) {
            const std::string w = str(s, "where");
            std::printf("  the template's scenario %s, flying it: %s%s\n", str(s, "name").c_str(),
                        w.empty() ? "" : (w + ": ").c_str(), str(s, "message").c_str());
        }
    }
    for (const json& c : f.value("checks", json::array())) {
        if (c.value("passed", false)) {
            continue;
        }
        std::string line = "  check case " + str(c, "name") + ": ";
        if (!str(c, "message").empty()) {
            line += str(c, "message");
        } else {
            line += "differs from its reference";
            for (const json& d : c.value("largest_differences", json::array())) {
                if (d.value("difference", 0.0) > d.value("allowed", 0.0)) {
                    line += " (" + str(d, "column") + " at " + number(d.value("time", 0.0)) + " s: " +
                            number(d.value("value", 0.0)) + ", reference " + number(d.value("reference", 0.0)) + ")";
                    break;
                }
            }
        }
        std::printf("%s\n", line.c_str());
    }
}

int command_check(const Args& a, rigg::Files& files) {
    allow(a, {"--run", "--no-flukt", "--json"}, 1);
    if (a.flag("--run") && a.flag("--no-flukt")) {
        throw UsageError("--run needs Flukt; leave out --no-flukt");
    }
    const rigg::Catalogue c = catalogue(a, files);
    const json r = rigg::check(a.positional[0], c, files, rigg::CheckOptions{.flukt = !a.flag("--no-flukt"), .run = a.flag("--run")});
    if (a.flag("--json")) {
        std::printf("%s\n", r.dump(2).c_str());
        return r.value("passed", false) ? exit_ok : exit_failed;
    }
    const std::string file = str(r, "file");
    const std::string vehicle_file = str(r, "vehicle_file");
    if (str(r, "kind") == "vehicle") {
        std::printf("%s: a vehicle file\n", file.c_str());
    } else if (vehicle_file != file) {
        std::printf("%s: a scenario flying %s\n", file.c_str(), vehicle_file.c_str());
    } else {
        std::printf("%s: a configuration with its vehicle in it\n", file.c_str());
    }
    if (r.contains("flukt")) {
        print_flukt(r.at("flukt"));
    }
    if (!r.at("template").is_null()) {
        const json& t = r.at("template");
        std::printf("Template: %s, version %d (%s)\n", str(t, "name").c_str(), t.value("version", 0),
                    str(t, "title").c_str());
    }
    if (r.contains("fits")) {
        if (r.at("fits").get<bool>()) {
            std::printf("It fits the template.\n");
        } else {
            print_problems("It does not fit the template:", r.at("problems"));
        }
    } else {
        print_problems("Problems:", r.at("problems"));
        if (r.contains("fitting_templates")) {
            std::printf("Not made by Rigg: the vehicle has no extension flukt.rigg.\n");
            const json& fitting = r.at("fitting_templates");
            if (fitting.empty()) {
                std::printf("It fits none of the templates Rigg knows.\n");
            } else {
                for (const json& name : fitting) {
                    std::printf("It fits the template %s: rigg adopt %s --template %s marks it as made from it.\n",
                                name.get<std::string>().c_str(), vehicle_file.c_str(), name.get<std::string>().c_str());
                }
            }
        }
    }
    if (r.contains("members")) {
        std::string members;
        for (const json& m : r.at("members")) {
            members += (members.empty() ? "" : ", ") + str(m, "name") + " (" + str(m, "kind") + ")";
        }
        std::printf("Members of the template's lists: %s\n", members.c_str());
    }
    if (r.contains("slots") && !r.at("slots").empty()) {
        std::size_t width = 0;
        for (const json& s : r.at("slots")) {
            width = std::max(width, str(s, "slot").size());
        }
        std::printf("Slots:\n");
        std::string previous;
        for (const json& s : r.at("slots")) {
            const std::string slot = str(s, "slot");
            const std::string context = str(s, "context");
            const std::string label = slot == previous ? std::string() : slot;
            std::printf("  %s  %s%s\n", pad(label, width).c_str(), context.empty() ? "" : (context + ": ").c_str(),
                        describe_fill(s).c_str());
            previous = slot;
        }
    }
    if (r.contains("generated")) {
        std::size_t width = 0;
        for (const json& g : r.at("generated")) {
            width = std::max(width, str(g, "method").size());
        }
        std::printf("Made by rigg generate:\n");
        for (const json& g : r.at("generated")) {
            const std::string state = str(g, "state");
            std::printf("  %s  %s\n", pad(str(g, "method"), width).c_str(),
                        state == "outdated" ? "out of date: see the notes"
                        : state == "changed" ? "changed since: see the notes"
                        : state == "missing" ? "incomplete: see the notes"
                                             : state.c_str());
        }
    }
    if (r.contains("warnings") && !r.at("warnings").empty()) {
        std::size_t width = 0;
        for (const json& w : r.at("warnings")) {
            width = std::max(width, str(w, "warning").size());
        }
        std::printf("Warnings:\n");
        for (const json& w : r.at("warnings")) {
            std::printf("  %s  %s: %s\n", pad(str(w, "warning"), width).c_str(), str(w, "state").c_str(),
                        str(w, "message").c_str());
        }
    }
    print_problems("Notes:", r.at("notes"));
    return r.value("passed", false) ? exit_ok : exit_failed;
}

int command_adopt(const Args& a, rigg::Files& files) {
    allow(a, {"--template"}, 1);
    if (a.value("--template").empty()) {
        throw UsageError("rigg adopt needs --template <name>; rigg check <file> says which templates the file fits");
    }
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::Template& t = c.get(a.value("--template"));
    rigg::adopt(a.positional[0], t, files);
    std::printf("%s is now marked as made from the template %s, version %d.\n", a.positional[0].c_str(),
                t.name.c_str(), t.version);
    return exit_ok;
}

int command_update(const Args& a, rigg::Files& files) {
    allow(a, {"--json"}, 1);
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::UpdateResult r = rigg::update(a.positional[0], c, files);
    if (a.flag("--json")) {
        std::printf("%s\n", r.to_json().dump(2).c_str());
        return exit_ok;
    }
    std::printf("Updated %s from version %d to version %d of its template:\n", a.positional[0].c_str(), r.from, r.to);
    for (const std::string& change : r.changes) {
        std::printf("  %s\n", change.c_str());
    }
    return exit_ok;
}

rigg::FillPlace fill_place(const Args& a) {
    return rigg::FillPlace{.mode = a.value("--mode"), .phase = a.value("--phase"), .profile = a.value("--profile")};
}

std::string describe_place(const std::string& pointer) {
    return rigg::jsonc::describe_pointer(pointer);
}

void print_fill(const rigg::FillResult& r, const std::string& slot, const json& value, bool term = false) {
    std::string what = value.is_string() ? value.get<std::string>() : value.dump();
    if (value.is_object() && value.contains("value") && value.contains("unit")) {
        what = value["value"].dump() + " " + value["unit"].get<std::string>();
    }
    for (const std::string& place : r.places) {
        if (term) {
            std::printf("Added the term %s to the sum %s at %s.\n", what.c_str(), slot.c_str(), describe_place(place).c_str());
        } else {
            std::printf("Filled the slot %s with %s at %s.\n", slot.c_str(), what.c_str(), describe_place(place).c_str());
        }
    }
    for (const std::string& change : r.changes) {
        std::printf("Changed the %s.\n", change.c_str());
    }
}

/// "<quantity>=<text>,..." as a map, for the options of a sounding.
std::map<std::string, std::string> pairs(const std::string& option, const std::string& text) {
    std::map<std::string, std::string> out;
    for (const std::string& item : names(text)) {
        const std::size_t equals = item.find('=');
        if (equals == std::string::npos || equals == 0 || equals + 1 == item.size()) {
            throw UsageError(option + " takes <quantity>=<" + (option == "--unit" ? "unit" : "name") + ">, separated by "
                             "commas, not \"" + item + "\"");
        }
        out[item.substr(0, equals)] = item.substr(equals + 1);
    }
    return out;
}

int command_import_sounding(const Args& a, rigg::Files& files) {
    allow(a, {"--id", "--column", "--unit", "--geopotential", "--inline", "--file", "--overwrite"}, 2);
    if (a.flag("--inline") && a.flag("--file")) {
        throw UsageError("give --inline or --file, not both");
    }
    rigg::SoundingOptions o;
    o.id = a.value("--id");
    o.columns = pairs("--column", a.value("--column"));
    o.units = pairs("--unit", a.value("--unit"));
    o.geopotential = a.flag("--geopotential");
    o.place = a.flag("--inline") ? rigg::ImportOptions::Place::inline_table
              : a.flag("--file") ? rigg::ImportOptions::Place::file
                                 : rigg::ImportOptions::Place::automatic;
    o.overwrite = a.flag("--overwrite");
    const rigg::SoundingResult r = rigg::import_sounding(a.positional[0], a.positional[1], files, o);
    std::string what = r.wind && r.air ? "the wind and the air" : r.wind ? "the wind" : "the air";
    std::printf("Imported the sounding %s: %s at %zu heights, from %s m to %s m.\n", r.id.c_str(), what.c_str(), r.points,
                number(std::round(r.bottom)).c_str(), number(std::round(r.top)).c_str());
    std::string read;
    for (const char* quantity : {"height", "pressure", "temperature", "speed", "direction", "north", "east"}) {
        if (const auto column = r.columns.find(quantity); column != r.columns.end()) {
            read += (read.empty() ? "" : ", ") + std::string(quantity) + " from \"" + column->second + "\"";
        }
    }
    std::printf("  read: %s\n", read.c_str());
    for (const std::string& conversion : r.conversions) {
        std::printf("  converted: %s\n", conversion.c_str());
    }
    std::string files_text;
    for (std::size_t k = 0; k < r.files.size(); ++k) {
        files_text += (k == 0 ? "" : k + 1 == r.files.size() ? " and " : ", ") + r.files[k];
    }
    std::string variables;
    for (std::size_t k = 0; k < r.variables.size(); ++k) {
        variables += (k == 0 ? "" : k + 1 == r.variables.size() ? " and " : ", ") + r.variables[k];
    }
    std::printf("Set the scenario's variables %s, tables of the altitude.\n", variables.c_str());
    if (!r.files.empty()) {
        std::printf("Wrote the tables %s beside it.\n", files_text.c_str());
    }
    for (const std::string& change : r.changes) {
        std::printf("Changed the scenario: %s.\n", change.c_str());
    }
    for (const std::string& note : r.notes) {
        std::printf("Note: %s\n", note.c_str());
    }
    return exit_ok;
}

int command_import_plates(const Args& a, rigg::Files& files) {
    allow(a, {"--plates", "--model", "--unit", "--origin", "--json"}, 2);
    rigg::PlatesOptions o;
    if (a.has("--model")) {
        o.model = a.value("--model");
    }
    o.unit = a.value("--unit");
    if (a.has("--origin")) {
        const std::vector<std::string> parts = names(a.value("--origin"));
        const UsageError wrong("--origin takes three numbers, <x>,<y>,<z>, not \"" + a.value("--origin") + "\"");
        if (parts.size() != 3) {
            throw wrong;
        }
        for (std::size_t i = 0; i < 3; ++i) {
            char* stop = nullptr;
            o.origin[i] = std::strtod(parts[i].c_str(), &stop);
            if (parts[i].empty() || stop != parts[i].c_str() + parts[i].size() || !std::isfinite(o.origin[i])) {
                throw wrong;
            }
        }
    }
    const rigg::PlatesResult r = rigg::import_plates(a.positional[0], a.positional[1], files, o);
    if (a.flag("--json")) {
        std::printf("%s\n", r.to_json().dump(2).c_str());
        return exit_ok;
    }
    std::printf("Imported %zu plate%s into the model %s, of %s m^2 in all.\n", r.plates, r.plates == 1 ? "" : "s", r.model.c_str(),
                number(r.area).c_str());
    std::string read;
    for (const auto& [what, column] : r.columns) {
        read += (read.empty() ? "" : ", ") + what + " from \"" + column + "\"";
    }
    std::printf("  read: %s\n", read.c_str());
    for (const std::string& conversion : r.conversions) {
        std::printf("  converted: %s\n", conversion.c_str());
    }
    for (const std::string& note : r.notes) {
        std::printf("Note: %s\n", note.c_str());
    }
    return exit_ok;
}

int command_import(const Args& a, rigg::Files& files) {
    if (a.flag("--plates")) {
        return command_import_plates(a, files);
    }
    // A sounding goes into a scenario, which needs no slot.
    if (!a.has("--slot") && a.positional.size() == 2) {
        const std::optional<std::string> text = files.read(a.positional[0]);
        bool vehicle = false;
        if (text) {
            try {
                vehicle = rigg::jsonc::Document(*text, a.positional[0]).value().value("kind", json()) == "vehicle";
            } catch (const rigg::Error&) {
                vehicle = false;
            }
        }
        if (!vehicle) {
            return command_import_sounding(a, files);
        }
    }
    allow(a, {"--slot", "--inputs", "--factor", "--id", "--column", "--input-column", "--unit", "--input-unit",
              "--negate", "--reference-area", "--reference-length", "--reference-span", "--reference-chord", "--per",
              "--origin", "--forward", "--out-of-range", "--inline", "--file", "--overwrite", "--fill", "--phase",
              "--profile", "--mode"},
          2);
    if (!a.has("--slot")) {
        throw UsageError("rigg import needs --slot <slot>: the slot the table is for");
    }
    if (!a.flag("--fill") && (a.has("--phase") || a.has("--profile") || a.has("--mode"))) {
        throw UsageError("--phase, --profile and --mode say where --fill fills the slot");
    }
    if (a.flag("--inline") && a.flag("--file")) {
        throw UsageError("give --inline or --file, not both");
    }
    rigg::ImportOptions o;
    o.slot = a.value("--slot");
    o.id = a.value("--id");
    o.input_column = a.value("--input-column");
    o.value_column = a.value("--column");
    o.inputs = names(a.value("--inputs"));
    o.factor = a.value("--factor");
    o.convention.unit = a.value("--unit");
    // One unit, or a unit for each input by name: alpha=deg,elevator=deg.
    if (const std::string units = a.value("--input-unit"); units.find('=') == std::string::npos) {
        o.convention.input_unit = units;
    } else {
        for (const std::string& item : names(units)) {
            const std::size_t equals = item.find('=');
            if (equals == std::string::npos || equals == 0 || equals + 1 == item.size()) {
                throw UsageError("--input-unit takes a unit, or <input>=<unit> for each input, not \"" + item + "\"");
            }
            o.convention.input_units[item.substr(0, equals)] = item.substr(equals + 1);
        }
    }
    o.convention.negate = names(a.value("--negate"));
    if (a.has("--reference-area")) {
        o.convention.reference_area = quantity("--reference-area", a.value("--reference-area"), "m^2", "m^2");
    }
    if (a.has("--reference-length")) {
        o.convention.reference_length = quantity("--reference-length", a.value("--reference-length"), "m", "m");
    }
    for (const char* option : {"--reference-span", "--reference-chord"}) {
        if (a.has(option)) {
            o.convention.reference_lengths[std::string("reference_") + (option + 12)] =
                quantity(option, a.value(option), "m", "m");
        }
    }
    if (a.has("--per")) {
        const std::string per = a.value("--per");
        if (per == "L/V") {
            o.convention.rate_divisor = 1.0;
        } else if (per == "L/(2V)" || per == "L/2V") {
            o.convention.rate_divisor = 2.0;
        } else {
            throw UsageError("--per takes L/V or L/(2V), not \"" + per + "\"");
        }
    }
    if (a.has("--origin")) {
        // In the values' unit unless it says its own.
        const std::string unit = a.value("--unit").empty() ? "m" : a.value("--unit");
        o.convention.origin = quantity("--origin", a.value("--origin"), "m", unit);
    }
    o.convention.forward = a.flag("--forward");
    if (a.has("--out-of-range")) {
        o.out_of_range = a.value("--out-of-range");
    }
    o.place = a.flag("--inline") ? rigg::ImportOptions::Place::inline_table
              : a.flag("--file") ? rigg::ImportOptions::Place::file
                                 : rigg::ImportOptions::Place::automatic;
    o.overwrite = a.flag("--overwrite");
    o.fill = a.flag("--fill");
    o.where = fill_place(a);
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::ImportResult r = rigg::import_table(a.positional[0], a.positional[1], c, files, o);
    std::string over;
    for (std::size_t k = 0; k < r.inputs.size(); ++k) {
        over += (k == 0 ? "" : k + 1 == r.inputs.size() ? " and " : ", ") + r.inputs[k] + " from " +
                number(r.ranges[k].first) + " to " + number(r.ranges[k].second);
    }
    const std::string where = r.file.empty() ? "in the vehicle file" : "in " + r.file;
    std::printf("Imported the table %s for %s: %zu points, %s, %s.\n", r.id.c_str(),
                r.term.empty() ? ("the slot " + o.slot).c_str() : ("the term " + r.term + " of " + o.slot).c_str(), r.points,
                over.c_str(), where.c_str());
    for (const std::string& conversion : r.conversions) {
        std::printf("  converted: %s\n", conversion.c_str());
    }
    if (o.fill) {
        print_fill(r.filled, o.slot, r.term.empty() ? r.id : r.term, !r.term.empty());
    }
    return exit_ok;
}

int command_fill(const Args& a, rigg::Files& files) {
    allow(a, {"--phase", "--profile", "--mode", "--reset"}, a.flag("--reset") ? 2 : 3);
    const rigg::Catalogue c = catalogue(a, files);
    const std::string& path = a.positional[0];
    const std::string& slot = a.positional[1];
    if (a.flag("--reset")) {
        const rigg::FillResult r = rigg::unfill(path, slot, c, files, fill_place(a));
        for (const std::string& place : r.places) {
            std::printf("Removed the filling of the slot %s at %s: the setup's holds there.\n", slot.c_str(),
                        describe_place(place).c_str());
        }
        return exit_ok;
    }
    // A number, a number with its unit ("300 ft^2"), or a name.
    const std::string text = a.positional[2];
    char* stop = nullptr;
    const double x = std::strtod(text.c_str(), &stop);
    json value = text;
    if (!text.empty() && stop == text.c_str() + text.size()) {
        value = x;
    } else if (stop != text.c_str() && *stop == ' ') {
        const std::size_t from = text.find_first_not_of(' ', static_cast<std::size_t>(stop - text.c_str()));
        if (from != std::string::npos) {
            value = json{{"value", x}, {"unit", text.substr(from)}};
        }
    }
    print_fill(rigg::fill(path, slot, value, c, files, fill_place(a)), slot, value);
    return exit_ok;
}

/// "a,b,c" as a list.
std::vector<std::string> list(const std::string& text) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t comma = std::min(text.find(',', start), text.size());
        if (comma > start) {
            out.push_back(text.substr(start, comma - start));
        }
        start = comma + 1;
    }
    return out;
}

int command_add(const Args& a, rigg::Files& files) {
    allow(a, {"--kind", "--choose", "--json"}, 3);
    const rigg::Catalogue c = catalogue(a, files);
    rigg::AddOptions options;
    options.kind = a.value("--kind");
    for (const std::string& item : list(a.value("--choose"))) {
        const std::size_t equals = item.find('=');
        if (equals == std::string::npos || equals == 0 || equals + 1 == item.size()) {
            throw UsageError("--choose takes <option>=<choice>, such as brake=left; not \"" + item + "\"");
        }
        options.choices[item.substr(0, equals)] = item.substr(equals + 1);
    }
    const rigg::MemberResult r = rigg::add_member(a.positional[0], a.positional[1], a.positional[2], c, files, options);
    if (a.flag("--json")) {
        std::printf("%s\n", r.to_json().dump(2).c_str());
        return exit_ok;
    }
    std::printf("Added the %s %s, a %s, to %s.\n", a.positional[1].c_str(), r.name.c_str(), r.kind.c_str(), a.positional[0].c_str());
    std::string slots;
    for (std::size_t i = 0; i < r.slots.size(); ++i) {
        slots += (i == 0 ? "" : i + 1 == r.slots.size() ? " and " : ", ") + r.slots[i];
    }
    std::printf("Its slots, which rigg fill fills: %s.\n", slots.c_str());
    return exit_ok;
}

int command_remove(const Args& a, rigg::Files& files) {
    allow(a, {"--json"}, 3);
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::MemberResult r = rigg::remove_member(a.positional[0], a.positional[1], a.positional[2], c, files);
    if (a.flag("--json")) {
        std::printf("%s\n", r.to_json().dump(2).c_str());
        return exit_ok;
    }
    std::printf("Removed the %s %s, a %s, from %s: %zu places, with its slots.\n", a.positional[1].c_str(), r.name.c_str(),
                r.kind.c_str(), a.positional[0].c_str(), r.places.size());
    return exit_ok;
}

int command_generate(const Args& a, rigg::Files& files) {
    allow(a, {"--method", "--slots", "--force", "--json"}, 1);
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::GenerateResult r = rigg::generate(
        a.positional[0], c, files,
        rigg::GenerateOptions{.methods = list(a.value("--method")), .slots = list(a.value("--slots")), .force = a.flag("--force")});
    if (a.flag("--json")) {
        std::printf("%s\n", r.to_json().dump(2).c_str());
        return exit_ok;
    }
    std::string methods;
    for (std::size_t i = 0; i < r.methods.size(); ++i) {
        methods += (i == 0 ? "" : i + 1 == r.methods.size() ? " and " : ", ") + r.methods[i];
    }
    std::printf("Ran %s on the inputs of %s.\n", methods.c_str(), a.positional[0].c_str());
    if (r.variables.empty() && r.files.empty() && r.filled.empty() && r.changes.empty() && r.left.empty()) {
        std::printf("Nothing changed: the vehicle file has what they give already.\n");
    }
    if (!r.variables.empty()) {
        std::string variables;
        for (std::size_t i = 0; i < r.variables.size(); ++i) {
            variables += (i == 0 ? "" : ", ") + r.variables[i];
        }
        std::printf("Wrote the variables %s.\n", variables.c_str());
    }
    for (const std::string& file : r.files) {
        std::printf("Wrote %s.\n", file.c_str());
    }
    for (const std::string& filled : r.filled) {
        std::printf("Filled the slot %s.\n", filled.c_str());
    }
    for (const std::string& change : r.changes) {
        std::printf("Changed the %s.\n", change.c_str());
    }
    if (!r.left.empty()) {
        std::printf("Left as they were, since they hold something of your own:\n");
        for (const std::string& left : r.left) {
            std::printf("  %s\n", left.c_str());
        }
    }
    return exit_ok;
}

int command_inputs(const Args& a, rigg::Files& files) {
    allow(a, {"--example", "--overwrite", "--json"}, 1);
    if (a.flag("--overwrite") && !a.flag("--example")) {
        throw UsageError("--overwrite goes with --example");
    }
    const rigg::Catalogue c = catalogue(a, files);
    if (a.flag("--example")) {
        const std::vector<std::string> written = rigg::write_example_inputs(a.positional[0], c, files, a.flag("--overwrite"));
        if (a.flag("--json")) {
            std::printf("%s\n", json{{"written", written}}.dump(2).c_str());
            return exit_ok;
        }
        std::printf("Wrote the template's example inputs into %s.\n", a.positional[0].c_str());
        for (const std::string& file : written) {
            if (file != a.positional[0]) {
                std::printf("Wrote %s.\n", file.c_str());
            }
        }
        std::printf("rigg generate %s runs the methods on them.\n", a.positional[0].c_str());
        return exit_ok;
    }
    const json r = rigg::describe_inputs(a.positional[0], c, files);
    if (a.flag("--json")) {
        std::printf("%s\n", r.dump(2).c_str());
        return exit_ok;
    }
    if (!r.value("inputs", false)) {
        std::printf("%s has no inputs for the methods: rigg inputs %s --example writes an example to start from.\n",
                    a.positional[0].c_str(), a.positional[0].c_str());
    } else if (r.contains("rocket")) {
        const json& k = r.at("rocket");
        const auto count = [&](const char* key, const char* one, const char* many) {
            const std::size_t n = k.value(key, std::size_t{0});
            return std::to_string(n) + " " + (n == 1 ? one : many);
        };
        std::printf("The rocket: %s m long, %s m across; %s of the body, %s, %s inside.\n",
                    number(k.value("length", 0.0)).c_str(), number(k.value("diameter", 0.0)).c_str(),
                    count("parts", "part", "parts").c_str(), count("fin_sets", "fin set", "fin sets").c_str(),
                    count("masses", "mass", "masses").c_str());
        if (k.contains("dry_mass")) {
            const json& m = k.at("dry_mass");
            std::printf("Without its motor: %s kg, its centre of mass %s m aft of the nose tip.\n",
                        number(m.value("mass", 0.0)).c_str(), number(m.value("xcg", 0.0)).c_str());
        }
        if (k.contains("motor")) {
            const json& m = k.at("motor");
            std::printf("The motor %s (%s): %s N s in %s s, %s kg of propellant in %s kg.\n", str(m, "name").c_str(),
                        str(m, "file").c_str(), number(m.value("impulse", 0.0)).c_str(),
                        number(m.value("burn_time", 0.0)).c_str(), number(m.value("propellant_mass", 0.0)).c_str(),
                        number(m.value("total_mass", 0.0)).c_str());
        }
    } else if (r.contains("problem")) {
        std::printf("The inputs: %s\n", str(r, "problem").c_str());
    }
    std::printf("Methods:\n");
    std::size_t width = 0;
    for (const json& m : r.at("methods")) {
        width = std::max(width, str(m, "name").size());
    }
    for (const json& m : r.at("methods")) {
        std::string slots;
        for (const json& s : m.at("slots")) {
            slots += (slots.empty() ? "" : ", ") + s.get<std::string>();
        }
        std::string state = m.value("ready", false) ? "ready" : "not ready: " + str(m, "missing");
        if (str(m, "generated") != "not generated") {
            state += "; generated, " + str(m, "generated");
        }
        std::printf("  %s  %s (%s): %s\n", pad(str(m, "name"), width).c_str(), str(m, "title").c_str(), slots.c_str(),
                    state.c_str());
        for (const json& d : m.value("details", json::array())) {
            std::printf("  %s    %s\n", pad("", width).c_str(), d.get<std::string>().c_str());
        }
    }
    return exit_ok;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const Args a = parse_args(argc, argv);
        rigg::DiskFiles files;
        if (a.command.empty() || a.command == "help") {
            usage(a.command.empty() ? stderr : stdout);
            return a.command.empty() ? exit_usage : exit_ok;
        }
        if (a.command == "--version") {
            std::printf("rigg %s, with flukt %s (%s)\n", std::string(rigg::version()).c_str(),
                        std::string(flukt::version()).c_str(), std::string(flukt::git_revision()).c_str());
            return exit_ok;
        }
        if (a.command == "templates") {
            return command_templates(a, files);
        }
        if (a.command == "template") {
            return command_template(a, files);
        }
        if (a.command == "new") {
            return command_new(a, files);
        }
        if (a.command == "check") {
            return command_check(a, files);
        }
        if (a.command == "update") {
            return command_update(a, files);
        }
        if (a.command == "adopt") {
            return command_adopt(a, files);
        }
        if (a.command == "import") {
            return command_import(a, files);
        }
        if (a.command == "fill") {
            return command_fill(a, files);
        }
        if (a.command == "add") {
            return command_add(a, files);
        }
        if (a.command == "remove") {
            return command_remove(a, files);
        }
        if (a.command == "inputs") {
            return command_inputs(a, files);
        }
        if (a.command == "generate") {
            return command_generate(a, files);
        }
        throw UsageError("unknown command \"" + a.command + "\"");
    } catch (const UsageError& e) {
        std::fprintf(stderr, "rigg: %s\nrigg --help lists the commands.\n", e.what());
        return exit_usage;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "rigg: %s\n", e.what());
        return exit_failed;
    }
}
