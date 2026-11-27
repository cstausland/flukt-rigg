// The command-line program: lists templates, writes new designs from them, and checks and
// adopts Flukt files (docs/user_guide.md).

#include <rigg/rigg.hpp>

#include <flukt/version.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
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

struct Args {
    std::string command;
    std::vector<std::string> positional;
    std::vector<std::string> template_folders;
    std::string template_name;
    std::string name;
    bool json = false;
    bool run = false;
    bool no_flukt = false;
    bool overwrite = false;
    std::vector<std::string> options;  // The options given, to check they suit the command.
};

Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                throw UsageError(arg + " needs a value");
            }
            return argv[++i];
        };
        if (arg.rfind("--", 0) == 0) {
            a.options.push_back(arg);
        }
        if (arg == "--templates") {
            a.template_folders.push_back(value());
        } else if (arg == "--template") {
            a.template_name = value();
        } else if (arg == "--name") {
            a.name = value();
        } else if (arg == "--json") {
            a.json = true;
        } else if (arg == "--run") {
            a.run = true;
        } else if (arg == "--no-flukt") {
            a.no_flukt = true;
        } else if (arg == "--overwrite") {
            a.overwrite = true;
        } else if (arg == "--version") {
            a.command = "--version";
        } else if (arg == "--help" || arg == "-h") {
            a.command = "help";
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

void allow(const Args& a, std::initializer_list<std::string_view> allowed, std::size_t positional) {
    for (const std::string& option : a.options) {
        if (option != "--templates" &&
            std::find(allowed.begin(), allowed.end(), option) == allowed.end()) {
            throw UsageError("rigg " + a.command + " does not take " + option);
        }
    }
    if (a.positional.size() != positional) {
        throw UsageError("rigg " + a.command + " takes " +
                         (positional == 0 ? std::string("no file") : positional == 1 ? "one file or folder" : "more files"));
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
    if (a.json) {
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
    if (a.json) {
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
    if (a.template_name.empty()) {
        throw UsageError("rigg new needs --template <name> (rigg templates lists them)");
    }
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::Template& t = c.get(a.template_name);
    const std::string folder = a.positional[0];
    const std::vector<std::string> written =
        rigg::create(t, folder, files, rigg::NewOptions{.name = a.name, .overwrite = a.overwrite});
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
    if (a.run && a.no_flukt) {
        throw UsageError("--run needs Flukt; leave out --no-flukt");
    }
    const rigg::Catalogue c = catalogue(a, files);
    const json r = rigg::check(a.positional[0], c, files, rigg::CheckOptions{.flukt = !a.no_flukt, .run = a.run});
    if (a.json) {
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
    if (a.template_name.empty()) {
        throw UsageError("rigg adopt needs --template <name>; rigg check <file> says which templates the file fits");
    }
    const rigg::Catalogue c = catalogue(a, files);
    const rigg::Template& t = c.get(a.template_name);
    rigg::adopt(a.positional[0], t, files);
    std::printf("%s is now marked as made from the template %s, version %d.\n", a.positional[0].c_str(),
                t.name.c_str(), t.version);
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
        throw UsageError("unknown command \"" + a.command + "\"");
    } catch (const UsageError& e) {
        std::fprintf(stderr, "rigg: %s\nrigg --help lists the commands.\n", e.what());
        return exit_usage;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "rigg: %s\n", e.what());
        return exit_failed;
    }
}
