// The command-line program: lists templates, writes new designs from them, and checks and
// adopts Flukt files (docs/user_guide.md).

#include <rigg/rigg.hpp>

#include <flukt/core/error.hpp>
#include <flukt/core/units.hpp>
#include <flukt/version.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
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
                 "      Shows what a template asks for: its slots and its starting scenarios.\n"
                 "  rigg new <folder> --template <name> [--name <text>] [--overwrite]\n"
                 "      Writes the template's starting files into the folder: a vehicle file,\n"
                 "      its scenarios and its tables. --name gives the vehicle's name.\n"
                 "  rigg check <vehicle file or scenario> [--run] [--no-flukt] [--json]\n"
                 "      Says whether Flukt accepts the file, whether the vehicle fits its\n"
                 "      template, and how each slot is filled. For a file without Rigg's\n"
                 "      extension, it says which templates the file fits. --run also runs a\n"
                 "      scenario, or a vehicle file's check cases; --no-flukt leaves Flukt out.\n"
                 "  rigg adopt <vehicle file> --template <name>\n"
                 "      Marks a vehicle file written by hand as made from a template it fits,\n"
                 "      by adding the extension flukt.rigg. Nothing else in it changes.\n"
                 "  rigg import <vehicle file> <table file> --slot <slot> [--id <id>]\n"
                 "              [--column <name>] [--input-column <name>] [--unit <unit>]\n"
                 "              [--input-unit <unit>] [--reference-area <area>]\n"
                 "              [--reference-length <length>] [--per L/V] [--origin <length>]\n"
                 "              [--forward] [--out-of-range clamp|linear|error] [--inline | --file]\n"
                 "              [--overwrite] [--fill [--phase <name> [--profile <name>] | --mode <name>]]\n"
                 "      Converts a table (CSV) from the convention it is given in to the\n"
                 "      template's, and adds it to the vehicle file under its ID (from the file's\n"
                 "      name if not given): in the file if it has at most ten points, else in\n"
                 "      data/<id>.csv beside it. --unit is the values' unit (1/deg, mm, lbf);\n"
                 "      --reference-area and --reference-length the reference of coefficients\n"
                 "      (\"127 cm^2\"); --per L/V damping per omega L/V instead of L/(2V);\n"
                 "      --origin and --forward where positions are measured from, as a distance\n"
                 "      aft of the vehicle's reference point, and whether forward. --fill also\n"
                 "      fills the slot with it. See templates.md, \"Importing tables\".\n"
                 "  rigg fill <vehicle file> <slot> <table ID or number>\n"
                 "            [--phase <name> [--profile <name>] | --mode <name>]\n"
                 "  rigg fill <vehicle file> <slot> --reset (--phase <name> [--profile <name>] | --mode <name>)\n"
                 "      Fills a slot with a table or a number: in the setup, or in a phase (of\n"
                 "      every profile that has one of that name, or of one) or a mode. --reset\n"
                 "      removes a phase's or a mode's own filling, so that the setup's holds.\n"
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
    "--input-unit", "--reference-area", "--reference-length", "--per", "--origin", "--out-of-range",
    "--phase", "--profile", "--mode"};
const std::vector<std::string_view> flag_options{"--json", "--run", "--no-flukt", "--overwrite", "--forward",
                                                 "--inline", "--file", "--fill", "--reset"};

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
            } else {
                a.values[arg] = argv[++i];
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

/// A quantity given as "<number> [unit]", in `si`; the unit is `default_unit` if not given.
double quantity(const std::string& option, const std::string& text, const std::string& si,
                const std::string& default_unit) {
    const std::size_t end = text.find_first_of(" \t");
    const std::string number_text = text.substr(0, end);
    std::string unit = end == std::string::npos ? default_unit : text.substr(text.find_first_not_of(" \t", end));
    char* stop = nullptr;
    const double x = std::strtod(number_text.c_str(), &stop);
    if (number_text.empty() || stop != number_text.c_str() + number_text.size()) {
        throw UsageError(option + " needs a number, with a unit if it is not in " + si + ": \"" + text + "\"");
    }
    try {
        return flukt::convert(x, unit, si);
    } catch (const flukt::Error& e) {
        throw UsageError(option + ": " + e.what());
    }
}

/// The value of an environment variable, empty if it is not set.
std::string environment(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t size = 0;
    std::string out;
    if (_dupenv_s(&value, &size, name) == 0 && value != nullptr) {
        out = value;
    }
    std::free(value);
    return out;
#else
    const char* value = std::getenv(name);
    return value != nullptr ? std::string(value) : std::string();
#endif
}

rigg::Catalogue catalogue(const Args& a, const rigg::Files& files) {
    rigg::Catalogue c = rigg::Catalogue::built_in();
    std::vector<std::string> folders;
    if (const std::string list = environment("RIGG_TEMPLATES"); !list.empty()) {
#ifdef _WIN32
        const char separator = ';';
#else
        const char separator = ':';
#endif
        std::size_t start = 0;
        while (start <= list.size()) {
            const std::size_t end = std::min(list.find(separator, start), list.size());
            if (end > start) {
                folders.push_back(list.substr(start, end - start));
            }
            start = end + 1;
        }
    }
    folders.insert(folders.end(), a.template_folders.begin(), a.template_folders.end());
    for (const std::string& folder : folders) {
        c.add_folder(folder, files);
    }
    return c;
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
    for (const rigg::Slot& s : t.slots) {
        std::string over = "a single value";
        if (!s.inputs.empty()) {
            over = "over";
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
    std::printf("\nStarting files: %zu, with the vehicle file %s\n", t.files.size(), t.vehicle.c_str());
    if (!t.scenarios.empty()) {
        std::printf("Starting scenarios:\n");
        for (const rigg::StartingScenario& s : t.scenarios) {
            std::printf("  %s  %s  %s\n", s.name.c_str(), s.file.c_str(), s.description.c_str());
        }
    }
    std::printf("\nrigg template %s --json gives the slots' descriptions and the rules.\n", t.name.c_str());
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
    std::printf("\nFill the slots with your own tables (rigg template %s lists them), then:\n", t.name.c_str());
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

rigg::FillPlace fill_place(const Args& a) {
    return rigg::FillPlace{.mode = a.value("--mode"), .phase = a.value("--phase"), .profile = a.value("--profile")};
}

std::string describe_place(const std::string& pointer) {
    return rigg::jsonc::describe_pointer(pointer);
}

void print_fill(const rigg::FillResult& r, const std::string& slot, const json& value) {
    const std::string what = value.is_string() ? value.get<std::string>() : value.dump();
    for (const std::string& place : r.places) {
        std::printf("Filled the slot %s with %s at %s.\n", slot.c_str(), what.c_str(), describe_place(place).c_str());
    }
    for (const std::string& change : r.changes) {
        std::printf("Changed the %s.\n", change.c_str());
    }
}

int command_import(const Args& a, rigg::Files& files) {
    allow(a, {"--slot", "--id", "--column", "--input-column", "--unit", "--input-unit", "--reference-area",
              "--reference-length", "--per", "--origin", "--forward", "--out-of-range", "--inline", "--file",
              "--overwrite", "--fill", "--phase", "--profile", "--mode"},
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
    o.convention.unit = a.value("--unit");
    o.convention.input_unit = a.value("--input-unit");
    if (a.has("--reference-area")) {
        o.convention.reference_area = quantity("--reference-area", a.value("--reference-area"), "m^2", "m^2");
    }
    if (a.has("--reference-length")) {
        o.convention.reference_length = quantity("--reference-length", a.value("--reference-length"), "m", "m");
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
    std::printf("Imported the table %s for the slot %s: %zu points, %s from %s to %s, %s.\n", r.id.c_str(),
                o.slot.c_str(), r.points, r.input.c_str(), number(r.input_min).c_str(), number(r.input_max).c_str(),
                r.file.empty() ? "in the vehicle file" : ("in " + r.file).c_str());
    for (const std::string& conversion : r.conversions) {
        std::printf("  converted: %s\n", conversion.c_str());
    }
    if (o.fill) {
        print_fill(r.filled, o.slot, r.id);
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
    const std::string text = a.positional[2];
    char* stop = nullptr;
    const double x = std::strtod(text.c_str(), &stop);
    const json value = !text.empty() && stop == text.c_str() + text.size() ? json(x) : json(text);
    print_fill(rigg::fill(path, slot, value, c, files, fill_place(a)), slot, value);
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
        if (a.command == "adopt") {
            return command_adopt(a, files);
        }
        if (a.command == "import") {
            return command_import(a, files);
        }
        if (a.command == "fill") {
            return command_fill(a, files);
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
