#include <rigg/design.hpp>
#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>

#include "internal.hpp"

#include <flukt/core/error.hpp>
#include <flukt/io/files.hpp>
#include <flukt/models/registry.hpp>
#include <flukt/sim/model.hpp>
#include <flukt/sim/simulation.hpp>
#include <flukt/sim/vehicle.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace rigg {

namespace {

std::string dump(const json& value) {
    return value.dump(-1, ' ', false, json::error_handler_t::replace);
}

std::string type_name(const json& value) {
    if (value.is_number()) {
        return "number";
    }
    if (value.is_string()) {
        return "string";
    }
    if (value.is_boolean()) {
        return "boolean";
    }
    if (value.is_object()) {
        return "object";
    }
    if (value.is_array()) {
        return "array";
    }
    return "null";
}

/// A number with a unit, as Flukt writes it: {"value": 0.35, "unit": "m"}.
bool is_unit_value(const json& value) {
    return value.is_object() && value.size() == 2 && value.contains("value") && value.contains("unit");
}

/// A name of a variable: letters, digits, '_' and '.', not starting with a digit.
bool is_name(const std::string& s) {
    if (s.empty() || (s[0] >= '0' && s[0] <= '9')) {
        return false;
    }
    return std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
    });
}

std::string lower_first(std::string s) {
    if (!s.empty() && s[0] >= 'A' && s[0] <= 'Z' && !(s.size() > 1 && s[1] >= 'A' && s[1] <= 'Z')) {
        s[0] = static_cast<char>(s[0] - 'A' + 'a');
    }
    return s;
}

/// The places that change the setup: each mode, and each phase of each profile (or of the
/// configuration, for a vehicle written in a configuration). `prefix` is the pointer that
/// stands where "/setup" stands in the setup.
struct Override {
    std::string prefix;
    std::string context;
};

std::vector<Override> overrides(const json& vehicle) {
    std::vector<Override> out;
    if (const json* modes = jsonc::lookup(vehicle, "/modes"); modes != nullptr && modes->is_object()) {
        for (const auto& [name, mode] : modes->items()) {
            out.push_back({"/modes/" + jsonc::escape_token(name), "mode " + name});
        }
    }
    const auto phases = [&](const json& list, const std::string& prefix, const std::string& context) {
        if (!list.is_array()) {
            return;
        }
        for (std::size_t i = 0; i < list.size(); ++i) {
            const json& phase = list[i];
            const std::string name = phase.is_object() && phase.contains("name") && phase.at("name").is_string()
                                         ? phase.at("name").get<std::string>()
                                         : std::to_string(i);
            out.push_back({prefix + "/" + std::to_string(i), context + "phase " + name});
        }
    };
    if (const json* profiles = jsonc::lookup(vehicle, "/profiles"); profiles != nullptr && profiles->is_object()) {
        for (const auto& [name, profile] : profiles->items()) {
            if (profile.is_object() && profile.contains("phases")) {
                phases(profile.at("phases"), "/profiles/" + jsonc::escape_token(name) + "/phases",
                       "profile " + name + ", ");
            }
        }
    }
    if (const json* list = jsonc::lookup(vehicle, "/phases")) {
        phases(*list, "/phases", "");
    }
    return out;
}

void apply_rule(const Rule& rule, const json* found, const std::string& at, bool in_override, Fit& fit) {
    const std::string why = rule.why.empty() ? "" : " (" + rule.why + ")";
    const auto problem = [&](const std::string& message) { fit.problems.push_back({at, message + why}); };
    if (in_override && found == nullptr) {
        return;  // A mode or a phase that leaves the place alone.
    }
    if (in_override && found->is_null() && rule.kind != Rule::Kind::absent) {
        problem("a mode or a phase removes what the template needs here");
        return;
    }
    switch (rule.kind) {
    case Rule::Kind::exists:
        if (found == nullptr) {
            problem("is missing");
        }
        break;
    case Rule::Kind::absent:
        if (found != nullptr && !found->is_null()) {
            problem("must not be given");
        }
        break;
    case Rule::Kind::equals:
        if (found == nullptr) {
            problem("is missing: the template's layout has " + dump(rule.value) + " here");
        } else if (*found != rule.value) {
            problem("the template's layout has " + dump(rule.value) + " here, not " + dump(*found));
        }
        break;
    case Rule::Kind::one_of: {
        std::string choices;
        for (std::size_t i = 0; i < rule.value.size(); ++i) {
            if (i > 0) {
                choices += i + 1 == rule.value.size() ? " or " : ", ";
            }
            choices += dump(rule.value[i]);
        }
        if (found == nullptr) {
            problem("is missing: the template needs " + choices + " here");
        } else if (std::find(rule.value.begin(), rule.value.end(), *found) == rule.value.end()) {
            problem("must be " + choices + ", not " + dump(*found));
        }
        break;
    }
    case Rule::Kind::type: {
        const std::string wanted = rule.value.get<std::string>();
        if (found == nullptr) {
            problem("is missing: the template needs a value of the type " + wanted + " here");
        } else if (type_name(*found) != wanted) {
            problem("must be of the type " + wanted + ", not " + type_name(*found));
        }
        break;
    }
    }
}

/// The variable a name refers to: among those of the same mode or phase, or of the setup.
const json* find_variable(const json& vehicle, const std::string& name, const std::string& variables_at) {
    const json* target = nullptr;
    if (is_name(name)) {
        if (!variables_at.empty()) {
            target = jsonc::lookup(vehicle, variables_at + "/" + jsonc::escape_token(name));
        }
        if (target == nullptr) {
            target = jsonc::lookup(vehicle, "/setup/variables/" + jsonc::escape_token(name));
        }
    }
    return target;
}

void classify(const Template& t, const Slot& slot, const json& def, const std::string& at, const std::string& context,
              const json& vehicle, const std::string& variables_at, Fit& fit) {
    SlotFill fill{slot.name, at, context, SlotFill::Kind::other, {}, {}, {}};
    const std::string label = "the slot " + slot.name;
    const auto problem = [&](const std::string& message) { fit.problems.push_back({at, label + ": " + message}); };
    const auto note = [&](const std::string& message) { fit.notes.push_back({at, label + " " + message}); };
    const auto check_table = [&](const json& table, const std::string& what, std::string& file) {
        if (slot.inputs.empty()) {
            problem("takes a single value, not a table");
        } else if (const std::string wrong = detail::inputs_problem(table.contains("inputs") ? table.at("inputs") : json::array(), slot);
                   !wrong.empty()) {
            // The message names the slot already.
            std::string message = wrong;
            const std::string named = "the slot " + slot.name + " ";
            if (const std::size_t at_name = message.find(named); at_name != std::string::npos) {
                message.replace(at_name, named.size(), "the slot ");
            }
            problem(what + " " + message);
        }
        if (table.at("table").is_string()) {
            file = table.at("table").get<std::string>();
        }
    };

    // A sum of terms, written as one: each term is checked as a slot's table is.
    if (!slot.terms.empty() && def.is_string() && !is_name(def.get<std::string>())) {
        fill.kind = SlotFill::Kind::sum;
        for (const detail::Term& term : detail::parse_sum(def.get<std::string>(), t)) {
            SlotFill::TermFill tf{term.text, term.factor, "unread", {}, {}};
            if (!term.read) {
                note("has the term \"" + term.text + "\", which Rigg cannot read; it does not check it");
            } else if (term.number) {
                tf.kind = "number";
            } else if (const json* target = find_variable(vehicle, term.name, variables_at); target == nullptr) {
                problem("the term " + term.text + " names " + term.name + ", which is not a variable of the vehicle");
            } else if (target->is_object() && target->contains("table")) {
                tf.kind = target->at("table").is_string() ? "table" : "inline_table";
                tf.table = term.name;
                check_table(*target, "the table " + term.name, tf.file);
            } else if (target->is_number() || is_unit_value(*target)) {
                tf.kind = "number";
                tf.table = term.name;
            } else {
                tf.kind = "expression";
                tf.table = term.name;
                note("has the term " + term.text + ", whose " + term.name +
                     (target->is_string() ? " is an expression; Rigg does not check what it depends on"
                                          : " is not a table or a number; Rigg does not check it"));
            }
            fill.terms.push_back(std::move(tf));
        }
        fit.slots.push_back(std::move(fill));
        return;
    }

    if (def.is_null()) {
        fill.kind = SlotFill::Kind::removed;
        problem("a mode or a phase may fill the slot with another table, but not remove it");
    } else if (def.is_number() || is_unit_value(def)) {
        fill.kind = SlotFill::Kind::number;
    } else if (def.is_object() && def.contains("table")) {
        fill.kind = SlotFill::Kind::inline_table;
        check_table(def, "its table", fill.file);
    } else if (def.is_string()) {
        const std::string name = def.get<std::string>();
        // A table by its ID: among the variables of the same mode or phase, or of the setup.
        const json* target = find_variable(vehicle, name, variables_at);
        if (target != nullptr && target->is_object() && target->contains("table")) {
            fill.kind = SlotFill::Kind::table;
            fill.table = name;
            check_table(*target, "the table " + name, fill.file);
        } else if (target != nullptr && (target->is_number() || is_unit_value(*target))) {
            fill.kind = SlotFill::Kind::number;
            fill.table = name;
        } else if (target != nullptr) {
            fill.kind = SlotFill::Kind::expression;
            fill.table = name;
            if (name == slot.default_fill && target->is_string()) {
                fit.slots.push_back(std::move(fill));
                return;  // The template's own estimate.
            }
            note("is the variable " + name + (target->is_string() ? ", an expression; Rigg does not check what it depends on"
                                                                  : ", which is not a table or a number; Rigg does not check it"));
        } else {
            fill.kind = SlotFill::Kind::expression;
            note("is the expression \"" + name + "\"; Rigg does not check what it depends on");
        }
    } else {
        fill.kind = SlotFill::Kind::other;
        note("is not a table, a number or an expression; Rigg does not check it");
    }
    fit.slots.push_back(std::move(fill));
}

/// Applies the template's updates from `from` to its version to the document. Throws
/// rigg::Error, naming the place, where the file has been changed where an update needs it.
std::vector<std::string> apply_updates(jsonc::Document& doc, const Template& t, int from) {
    if (static_cast<int>(t.updates.size()) != t.version - 1) {
        throw Error("the template " + t.name + " has no updates from version " + std::to_string(from) +
                    "; make the design again from the template, or change its file by hand");
    }
    std::vector<std::string> changes;
    for (const TemplateUpdate& u : t.updates) {
        if (u.to <= from) {
            continue;
        }
        changes.push_back("version " + std::to_string(u.to) + ": " + u.description);
        for (const UpdateEdit& e : u.edits) {
            const std::string where = jsonc::describe_pointer(e.at);
            const std::optional<json> found = doc.get(e.at);
            if (e.kind == UpdateEdit::Kind::set) {
                if (!found) {
                    doc.set_ordered(e.at, e.ordered, e.comment);
                    changes.push_back("added " + where);
                } else if (*found != e.value) {
                    throw Error(where + " is in the file already, as " + dump(*found) + "; version " +
                                std::to_string(u.to) + " of the template has " + dump(e.value) +
                                " there. Rename or remove the file's own, then update");
                }
            } else if (found && *found == e.value) {
                doc.set(e.at, e.with);
                changes.push_back("changed " + where);
            } else if (!(found && *found == e.with) && !e.optional) {
                throw Error(where + (found ? " has been changed to " + dump(*found) : std::string(" is missing")) +
                            ", where version " + std::to_string(u.to) + " of the template changes " + dump(e.value) +
                            " to " + dump(e.with) + ". Set it back, or make the change by hand and set the extension's version");
            }
        }
    }
    doc.set(std::string(extension_pointer) + "/version", t.version);
    return changes;
}

std::string kind_name(SlotFill::Kind kind) {
    switch (kind) {
    case SlotFill::Kind::table: return "table";
    case SlotFill::Kind::inline_table: return "inline_table";
    case SlotFill::Kind::number: return "number";
    case SlotFill::Kind::expression: return "expression";
    case SlotFill::Kind::other: return "other";
    case SlotFill::Kind::missing: return "missing";
    case SlotFill::Kind::removed: return "removed";
    case SlotFill::Kind::sum: return "sum";
    }
    return {};
}

/// A moment of a flight, from the event log's snapshot of geo.speed, geo.altitude and
/// geo.velocity_ned.z: its time, speed over the ground, altitude and rate of climb.
json flight_point(const flukt::LogEntry& e) {
    return {{"time", e.time}, {"speed", e.values[0]}, {"altitude", e.values[1]}, {"vertical_speed", -e.values[2]}};
}

/// Sets a configuration up with Flukt, and runs it if asked. A run notes, for the warnings,
/// the start and the end of each of the phases it is to note ("phases"), the largest magnitude
/// of each variable it is to note ("maxima"), the period of the orbit it starts on ("orbit"),
/// and the state at its end ("end_state").
json flukt_setup(const json& config, const std::string& base_dir,
                 const std::shared_ptr<const flukt::FileProvider>& provider, bool run, const detail::RunNotes& notes) {
    try {
        const std::shared_ptr<const flukt::Model> model =
            flukt::build_model(config, base_dir, flukt::SetupOptions{.files = provider});
        json out = {{"passed", true}};
        if (run) {
            flukt::Simulation sim(model);
            bool snapshot = false;
            if (!notes.phases.empty()) {
                try {
                    sim.set_snapshot_variables({"geo.speed", "geo.altitude", "geo.velocity_ned.z"});
                    snapshot = true;
                } catch (const std::exception&) {
                    // A flight without a speed over the ground: nothing to note.
                }
            }
            // The start: the simulation logs it as it is made, before the snapshot is set.
            json initial;
            if (snapshot) {
                initial = {{"time", sim.time()}, {"speed", sim.get("geo.speed")}, {"altitude", sim.get("geo.altitude")},
                           {"vertical_speed", -sim.get("geo.velocity_ned.z")}};
            }
            if (notes.orbit) {
                try {
                    // The period from the orbit's energy, -mu / 2a, which gives the central body's mu.
                    const double a = sim.get("orbit.semi_major_axis");
                    const double mu = -2.0 * a * sim.get("orbit.specific_energy");
                    if (a > 0.0 && mu > 0.0) {
                        out["orbit"] = {{"semi_major_axis", a}, {"period", 2.0 * std::numbers::pi * std::sqrt(a * a * a / mu)}};
                    }
                } catch (const std::exception&) {
                    // Not in orbit: nothing to note.
                }
            }
            // The maxima: the flight goes a step at a time to note them.
            struct Tracked {
                const detail::RunNotes::Maximum* maximum;
                flukt::VarRef ref;
                double value = -1.0;
                double time = 0.0;
                std::string phase;
            };
            std::vector<Tracked> tracked;
            if (model->can_end) {
                for (const detail::RunNotes::Maximum& m : notes.maxima) {
                    try {
                        tracked.push_back({&m, sim.var(m.variable), -1.0, 0.0, {}});
                    } catch (const std::exception&) {
                        // Not a variable of this flight: nothing to note.
                    }
                }
            }
            if (tracked.empty()) {
                sim.run();
            } else {
                std::string phase = sim.phase();
                double phase_start = sim.time();
                const auto note = [&] {
                    for (Tracked& k : tracked) {
                        const std::vector<std::string>& in = k.maximum->phases;
                        if ((!in.empty() && std::find(in.begin(), in.end(), phase) == in.end()) ||
                            sim.time() - phase_start < k.maximum->settle) {
                            continue;
                        }
                        const double x = std::abs(sim.get(k.ref));
                        if (x > k.value) {
                            k.value = x;
                            k.time = sim.time();
                            k.phase = phase;
                        }
                    }
                };
                note();
                while (sim.status().running()) {
                    sim.step();
                    if (sim.phase() != phase) {
                        phase = sim.phase();
                        phase_start = sim.time();
                    }
                    note();
                }
                for (const Tracked& k : tracked) {
                    if (k.value >= 0.0) {
                        out["maxima"][k.maximum->variable] = {{"value", k.value}, {"time", k.time}, {"phase", k.phase}};
                    }
                }
            }
            const flukt::RunStatus& status = sim.status();
            if (snapshot) {
                for (const std::string& phase : notes.phases) {
                    const std::string started = "phase '" + phase + "' started";
                    const std::string ended = "phase '" + phase + "' ended";
                    json noted = json::object();
                    for (const flukt::LogEntry& e : sim.events()) {
                        const bool at_start = e.values.size() < 3 && e.time == initial.value("time", 0.0);
                        if (e.values.size() < 3 && !at_start) {
                            continue;
                        }
                        if (!noted.contains("start") && e.text == started) {
                            noted["start"] = at_start ? initial : flight_point(e);
                        } else if (noted.contains("start") && !noted.contains("end") && e.text.starts_with(ended)) {
                            noted["end"] = at_start ? initial : flight_point(e);
                        }
                    }
                    if (!noted.empty()) {
                        out["phases"][phase] = std::move(noted);
                    }
                }
            }
            out["ran"] = true;
            out["end_time"] = sim.time();
            out["end"] = status.message;
            try {
                const std::vector<double> velocity = sim.get_values("geo.velocity_ned");
                out["end_state"] = {{"time", sim.time()}, {"speed", sim.get("geo.speed")}, {"altitude", sim.get("geo.altitude")},
                                    {"height_above_terrain", sim.get("geo.height_above_terrain")},
                                    {"vertical_speed", -velocity.at(2)}};
            } catch (const std::exception&) {
                // A flight without them: nothing to note.
            }
            if (status.failed()) {
                out["passed"] = false;
                out["message"] = status.message;
            }
        }
        return out;
    } catch (const flukt::ConfigError& e) {
        return {{"passed", false}, {"where", e.where()}, {"message", e.message()}};
    } catch (const std::exception& e) {
        return {{"passed", false}, {"message", e.what()}};
    }
}

/// Checks a file with Flukt: a scenario is set up (and run); a vehicle file is checked with
/// its check cases, and since a vehicle alone cannot be set up without a world to fly in, the
/// template's starting scenarios are set up (and run) flying it.
json flukt_check(const std::string& path, const std::string& kind, const std::string& text, const Files& files,
                 const CheckOptions& options, const Template* t, const detail::RunNotes& notes) {
    const std::shared_ptr<const flukt::FileProvider> provider = flukt_file_provider(files);
    const std::string folder = parent_folder(path);
    if (kind != "vehicle") {
        try {
            return flukt_setup(flukt::parse_json(text, path), folder, provider, options.run, notes);
        } catch (const flukt::ConfigError& e) {
            return {{"passed", false}, {"where", e.where()}, {"message", e.message()}};
        }
    }
    json out;
    try {
        const json report = flukt::check_vehicle(path, options.run, "", flukt::SetupOptions{.files = provider});
        out = {{"passed", report.value("passed", false)}, {"checks", report.value("checks", json::array())}};
    } catch (const flukt::ConfigError& e) {
        return {{"passed", false}, {"where", e.where()}, {"message", e.message()}};
    } catch (const std::exception& e) {
        return {{"passed", false}, {"message", e.what()}};
    }
    if (t != nullptr) {
        out["scenarios"] = json::array();
        for (const StartingScenario& s : t->scenarios) {
            json config = jsonc::Document(t->files.at(s.file), t->origin + "/" + s.file).value();
            const std::string vehicle = relative_path(path, folder);
            if (config.contains("vehicle") && config.at("vehicle").is_object()) {
                config["vehicle"]["file"] = vehicle;
            } else {
                config["vehicle"] = vehicle;
            }
            json result = flukt_setup(config, folder, provider, options.run, notes);
            result["name"] = s.name;
            if (!result.value("passed", false)) {
                out["passed"] = false;
            }
            out["scenarios"].push_back(std::move(result));
        }
    }
    return out;
}

} // namespace

json Extension::to_json() const {
    return {{"template", template_name}, {"version", version}};
}

json UpdateResult::to_json() const {
    return {{"from", from}, {"to", to}, {"changes", changes}};
}

std::string Problem::where() const {
    return jsonc::describe_pointer(at);
}

json Problem::to_json() const {
    return {{"at", at}, {"where", where()}, {"message", message}};
}

json SlotFill::to_json() const {
    json out = {{"slot", slot}, {"at", at}, {"where", jsonc::describe_pointer(at)}, {"kind", kind_name(kind)}};
    if (!context.empty()) {
        out["context"] = context;
    }
    if (!table.empty()) {
        out["table"] = table;
    }
    if (!file.empty()) {
        out["file"] = file;
    }
    if (kind == Kind::sum) {
        out["terms"] = json::array();
        for (const TermFill& t : terms) {
            json term = {{"term", t.term}, {"kind", t.kind}};
            if (!t.factor.empty()) {
                term["factor"] = t.factor;
            }
            if (!t.table.empty()) {
                term["table"] = t.table;
            }
            if (!t.file.empty()) {
                term["file"] = t.file;
            }
            out["terms"].push_back(term);
        }
    }
    return out;
}

json Fit::to_json() const {
    json out = {{"fits", fits()}, {"problems", json::array()}, {"notes", json::array()}, {"slots", json::array()}};
    for (const Problem& p : problems) {
        out["problems"].push_back(p.to_json());
    }
    for (const Problem& p : notes) {
        out["notes"].push_back(p.to_json());
    }
    for (const SlotFill& s : slots) {
        out["slots"].push_back(s.to_json());
    }
    if (!members.empty()) {
        out["members"] = json::array();
        for (const ListMember& m : members) {
            out["members"].push_back({{"list", m.list}, {"name", m.name}, {"kind", m.kind}});
        }
    }
    return out;
}

std::optional<Extension> read_extension(const json& file, std::vector<Problem>& problems) {
    const json* e = jsonc::lookup(file, extension_pointer);
    if (e == nullptr) {
        return std::nullopt;
    }
    const std::string at = extension_pointer;
    Extension out;
    if (!e->is_object()) {
        problems.push_back({at, "expected an object such as {\"template\": \"rocket.passive_axisymmetric\", \"version\": 1}"});
        return out;
    }
    const std::vector<std::string> known{"template", "version", "inputs", "generated", "warnings"};
    for (const auto& [key, value] : e->items()) {
        if (std::find(known.begin(), known.end(), key) == known.end()) {
            const std::string close = flukt::closest_match(key, known);
            problems.push_back({at + "/" + jsonc::escape_token(key),
                                "Rigg does not know this key" + (close.empty() ? "" : "; did you mean \"" + close + "\"?")});
        }
    }
    if (e->contains("inputs")) {
        if (e->at("inputs").is_object()) {
            out.inputs = e->at("inputs");
        } else {
            problems.push_back({at + "/inputs", "expected an object of the methods' inputs (rigg inputs --example writes one)"});
        }
    }
    if (e->contains("generated")) {
        if (e->at("generated").is_object()) {
            out.generated = e->at("generated");
        } else {
            problems.push_back({at + "/generated", "expected an object of what the methods made, by method, as rigg generate writes it"});
        }
    }
    if (e->contains("warnings")) {
        if (e->at("warnings").is_object() || e->at("warnings") == false) {
            out.warnings = e->at("warnings");
        } else {
            problems.push_back({at + "/warnings", "expected false for no warnings, or an object of the warnings' limits, "
                                                  "such as {\"static_margin\": {\"min\": 1.5}}"});
        }
    }
    if (!e->contains("template") || !e->at("template").is_string()) {
        problems.push_back({at + "/template", "expected the name of the template the file was made from"});
    } else {
        out.template_name = e->at("template").get<std::string>();
    }
    if (!e->contains("version") || !e->at("version").is_number_integer() || e->at("version").get<int>() < 1) {
        problems.push_back({at + "/version", "expected the version of the template, a whole number from 1"});
    } else {
        out.version = e->at("version").get<int>();
    }
    return out;
}

Fit check_fit(const Template& base, const json& vehicle) {
    Fit fit;
    // With the slots and rules of the members of its lists.
    std::optional<Template> expanded;
    if (!base.lists.empty()) {
        std::vector<std::pair<std::string, std::string>> list_problems;
        expanded = base.with_members(vehicle, list_problems);
        for (auto& [at, message] : list_problems) {
            fit.problems.push_back({at, message});
        }
        fit.members = expanded->members;
    }
    const Template& t = expanded ? *expanded : base;
    const std::vector<Override> changes = overrides(vehicle);
    const auto under_setup = [](const std::string& at) { return at.compare(0, 7, "/setup/") == 0; };

    for (const Rule& rule : t.rules) {
        apply_rule(rule, jsonc::lookup(vehicle, rule.at), rule.at, false, fit);
        if (under_setup(rule.at)) {
            for (const Override& o : changes) {
                const std::string at = o.prefix + rule.at.substr(6);
                apply_rule(rule, jsonc::lookup(vehicle, at), at, true, fit);
            }
        }
    }

    // The sums each member of a list adds a term to.
    for (const TemplateList& list : base.lists) {
        std::vector<std::string> names;
        for (const ListMember& m : fit.members) {
            if (m.list == list.name) {
                names.push_back(m.name);
            }
        }
        for (const ListSum& sum : list.sums) {
            const auto check_sum = [&](const json* found, const std::string& at, bool in_override) {
                if (in_override && found == nullptr) {
                    return;
                }
                if (!sum.adds_up(found, names)) {
                    fit.problems.push_back({at, std::string(found == nullptr ? "is missing: " : "") + "the template's layout has " +
                                                    dump(sum.value_for(names)) + " here, a term for each " + list.member + " (" +
                                                    lower_first(sum.title) + "), which rigg add and rigg remove keep up to date"});
                }
            };
            check_sum(jsonc::lookup(vehicle, sum.at), sum.at, false);
            if (under_setup(sum.at)) {
                for (const Override& o : changes) {
                    const std::string at = o.prefix + sum.at.substr(6);
                    check_sum(jsonc::lookup(vehicle, at), at, true);
                }
            }
        }
    }

    for (const Slot& slot : t.slots) {
        if (const json* def = jsonc::lookup(vehicle, slot.at)) {
            classify(t, slot, *def, slot.at, "", vehicle, "", fit);
        } else {
            fit.slots.push_back({slot.name, slot.at, "", SlotFill::Kind::missing, {}, {}, {}});
            if (slot.required) {
                fit.problems.push_back({slot.at, "the slot " + slot.name + " (" + lower_first(slot.title) + ") is not filled"});
            }
        }
        if (under_setup(slot.at)) {
            for (const Override& o : changes) {
                const std::string at = o.prefix + slot.at.substr(6);
                if (const json* def = jsonc::lookup(vehicle, at)) {
                    classify(t, slot, *def, at, o.context, vehicle, o.prefix + "/variables", fit);
                }
            }
        }
    }
    return fit;
}

json check(const std::string& path, const Catalogue& catalogue, const Files& files, const CheckOptions& options) {
    const std::optional<std::string> text = files.read(path);
    if (!text) {
        throw Error("cannot read the file '" + path + "'");
    }
    const jsonc::Document doc(*text, path);
    const json& value = doc.value();
    if (!value.is_object()) {
        throw Error(path + ": expected an object, as in every Flukt file");
    }
    const json kind_value = value.value("kind", json("configuration"));
    const std::string kind = kind_value.is_string() ? kind_value.get<std::string>() : "configuration";
    if (kind == "group") {
        throw Error(path + ": a group file; Rigg opens vehicle files and scenarios, not groups yet");
    }

    json report = {{"file", path}, {"kind", kind == "vehicle" ? "vehicle" : "configuration"}};
    std::vector<Problem> problems;
    std::vector<Problem> notes;

    // The file that holds the vehicle: this one, or the vehicle file a scenario names.
    std::string vehicle_path = path;
    json vehicle = value;
    std::string vehicle_text = *text;
    bool have_vehicle = true;
    if (kind != "vehicle" && jsonc::lookup(value, extension_pointer) == nullptr) {
        const json* ref = jsonc::lookup(value, "/vehicle");
        std::string file;
        if (ref != nullptr && ref->is_string()) {
            file = ref->get<std::string>();
        } else if (ref != nullptr && ref->is_object() && ref->contains("file") && ref->at("file").is_string()) {
            file = ref->at("file").get<std::string>();
        }
        if (!file.empty()) {
            vehicle_path = join_path(parent_folder(path), file);
            if (std::optional<std::string> read = files.read(vehicle_path)) {
                vehicle_text = *std::move(read);
                vehicle = jsonc::Document(vehicle_text, vehicle_path).value();
            } else {
                have_vehicle = false;
                problems.push_back({"/vehicle", "cannot read the vehicle file '" + vehicle_path + "'"});
            }
        }
    }
    report["vehicle_file"] = vehicle_path;

    std::optional<Extension> extension;
    if (have_vehicle) {
        extension = read_extension(vehicle, problems);
    }
    const Template* t = extension && !extension->template_name.empty() ? catalogue.find(extension->template_name) : nullptr;

    // The warnings, with the limits the extension gives them; a flight notes what they read,
    // such as the speed leaving the rail.
    std::vector<TemplateWarning> warnings;
    detail::RunNotes run_notes;
    if (t != nullptr && extension) {
        warnings = detail::design_warnings(*t, extension->warnings, problems);
        run_notes = detail::run_notes(warnings, *t, vehicle);
    }
    if (options.flukt) {
        report["flukt"] = flukt_check(path, kind, *text, files, options, t, run_notes);
    }

    report["template"] = nullptr;
    if (extension && !extension->template_name.empty()) {
        if (t == nullptr) {
            std::vector<std::string> names;
            for (const Template& known : catalogue.templates()) {
                names.push_back(known.name);
            }
            const std::string close = flukt::closest_match(extension->template_name, names);
            problems.push_back({std::string(extension_pointer) + "/template",
                                "Rigg does not know the template \"" + extension->template_name + "\"" +
                                    (close.empty() ? "" : "; did you mean \"" + close + "\"?") +
                                    " (rigg check --templates <folder> adds templates of your own)"});
        } else {
            report["template"] = {{"name", t->name}, {"version", extension->version}, {"title", t->title},
                                  {"latest_version", t->version}};
            if (extension->version > t->version) {
                problems.push_back({std::string(extension_pointer) + "/version",
                                    "made with version " + std::to_string(extension->version) + " of the template, but this Rigg knows only up to version " +
                                        std::to_string(t->version) + "; update Rigg"});
            } else if (extension->version < t->version) {
                // Checked as it would be once updated, which is what the user is to do.
                const std::string at = std::string(extension_pointer) + "/version";
                const std::string made = "made with version " + std::to_string(extension->version) +
                                         " of the template, which is now at version " + std::to_string(t->version);
                try {
                    jsonc::Document updated(vehicle_text, vehicle_path);
                    const std::vector<std::string> changes = apply_updates(updated, *t, extension->version);
                    std::string what;
                    for (const TemplateUpdate& u : t->updates) {
                        if (u.to > extension->version) {
                            what += " " + u.description;
                        }
                    }
                    problems.push_back({at, made + ": rigg update " + vehicle_path + " updates it." + what});
                    const Fit fit = check_fit(*t, updated.value());
                    for (const Problem& p : fit.problems) {
                        problems.push_back({p.at, "after the update: " + p.message});
                    }
                    notes.insert(notes.end(), fit.notes.begin(), fit.notes.end());
                    report["slots"] = fit.to_json()["slots"];
                } catch (const Error& e) {
                    problems.push_back({at, made + ", and rigg update cannot update it: " + e.what()});
                }
            } else {
                Fit fit = check_fit(*t, vehicle);
                problems.insert(problems.end(), fit.problems.begin(), fit.problems.end());
                notes.insert(notes.end(), fit.notes.begin(), fit.notes.end());
                const json fit_json = fit.to_json();
                report["slots"] = fit_json["slots"];
                if (fit_json.contains("members")) {
                    report["members"] = fit_json["members"];
                }
                // What the methods made: up to date with the inputs?
                const std::vector<detail::GeneratedStatus> status =
                    detail::generated_status(vehicle, *extension, *t, parent_folder(vehicle_path), files);
                if (!status.empty()) {
                    report["generated"] = json::array();
                    // Rigg knows what the expressions it wrote depend on.
                    std::vector<std::string> expressions;
                    for (const auto& [method, record] : extension->generated.items()) {
                        if (const json* variables = jsonc::lookup(record, "/variables"); variables != nullptr && variables->is_object()) {
                            for (const auto& [id, hash] : variables->items()) {
                                expressions.push_back("is the variable " + id + ", an expression;");
                            }
                        }
                    }
                    std::erase_if(notes, [&](const Problem& p) {
                        return std::any_of(expressions.begin(), expressions.end(),
                                           [&](const std::string& e) { return p.message.find(e) != std::string::npos; });
                    });
                }
                for (const detail::GeneratedStatus& s : status) {
                    report["generated"].push_back(s.to_json());
                    if (s.state != "up to date") {
                        std::string message = "what the method " + s.method + " made is " +
                                              (s.state == "outdated" ? "out of date" : s.state == "changed" ? "changed" : s.state == "missing" ? "incomplete" : "unknown") + ": ";
                        for (std::size_t i = 0; i < s.details.size(); ++i) {
                            message += (i == 0 ? "" : "; ") + s.details[i];
                        }
                        if (s.state != "unknown") {
                            message += ". rigg generate " + vehicle_path + " --method " + s.method + " makes it again";
                        }
                        notes.push_back({std::string(extension_pointer) + "/generated/" + jsonc::escape_token(s.method), message});
                    }
                }
            }
            if (extension->version == t->version && !warnings.empty()) {
                report["warnings"] = json::array();
                for (const detail::WarningResult& w :
                     detail::check_warnings(warnings, vehicle, *t, parent_folder(vehicle_path), files,
                                            report.value("flukt", json::object()))) {
                    report["warnings"].push_back(w.to_json());
                }
            }
        }
    }
    const bool rigg_file = extension.has_value();
    if (rigg_file) {
        report["fits"] = problems.empty();
    } else if (have_vehicle) {
        json fitting = json::array();
        for (const Template& candidate : catalogue.templates()) {
            if (check_fit(candidate, vehicle).fits()) {
                fitting.push_back(candidate.name);
            }
        }
        report["fitting_templates"] = fitting;
    }
    report["problems"] = json::array();
    for (const Problem& p : problems) {
        report["problems"].push_back(p.to_json());
    }
    report["notes"] = json::array();
    for (const Problem& p : notes) {
        report["notes"].push_back(p.to_json());
    }
    const bool flukt_passed = !options.flukt || report["flukt"].value("passed", false);
    report["passed"] = flukt_passed && problems.empty();
    return report;
}

std::vector<std::string> create(const Template& t, const std::string& folder, Files& files, const NewOptions& options) {
    // The example inputs' files are rigg inputs --example's to write.
    const auto example = [&](const std::string& path) {
        return std::find(t.example_files.begin(), t.example_files.end(), path) != t.example_files.end();
    };
    std::vector<std::string> there;
    for (const auto& [path, content] : t.files) {
        const std::string target = join_path(folder, path);
        if (!example(path) && files.exists(target)) {
            there.push_back(target);
        }
    }
    if (!there.empty() && !options.overwrite) {
        std::string message = "these files are there already:";
        for (const std::string& p : there) {
            message += "\n  " + p;
        }
        throw Error(message + "\nChoose another folder, or replace them with --overwrite.");
    }
    std::vector<std::string> written;
    for (const auto& [path, content] : t.files) {
        if (example(path)) {
            continue;
        }
        const std::string target = join_path(folder, path);
        std::string out = content;
        if (path == t.vehicle) {
            jsonc::Document doc(content, target);
            doc.set(extension_pointer, json{{"template", t.name}, {"version", t.version}});
            if (!options.name.empty()) {
                doc.set("/name", options.name);
            }
            out = doc.text();
        }
        files.write(target, out);
        written.push_back(target);
    }
    return written;
}

UpdateResult update(const std::string& path, const Catalogue& catalogue, Files& files) {
    const std::optional<std::string> text = files.read(path);
    if (!text) {
        throw Error("cannot read the file '" + path + "'");
    }
    jsonc::Document doc(*text, path);
    std::vector<Problem> problems;
    const std::optional<Extension> e = read_extension(doc.value(), problems);
    if (!e) {
        throw Error(path + " is not made from a template: it has no extension flukt.rigg");
    }
    if (!problems.empty()) {
        throw Error(path + ": " + problems.front().where() + ": " + problems.front().message);
    }
    const Template& t = catalogue.get(e->template_name);
    if (e->version == t.version) {
        throw Error(path + " is made with version " + std::to_string(t.version) + " of the template " + t.name +
                    ", its latest: there is nothing to update");
    }
    if (e->version > t.version) {
        throw Error(path + " is made with version " + std::to_string(e->version) + " of the template " + t.name +
                    ", but this Rigg knows only up to version " + std::to_string(t.version) + "; update Rigg");
    }
    UpdateResult r;
    r.from = e->version;
    r.to = t.version;
    try {
        r.changes = apply_updates(doc, t, e->version);
    } catch (const Error& error) {
        throw Error(path + ": cannot update it from version " + std::to_string(e->version) + ": " + error.what());
    }
    const Fit fit = check_fit(t, doc.value());
    if (!fit.fits()) {
        std::string message = path + " would not fit version " + std::to_string(t.version) + " of the template " +
                              t.name + " once updated, so it is left as it was:";
        for (const Problem& p : fit.problems) {
            message += "\n  " + (p.at.empty() ? "" : p.where() + ": ") + p.message;
        }
        throw Error(message);
    }
    files.write(path, doc.text());
    return r;
}

void adopt(const std::string& path, const Template& t, Files& files) {
    const std::optional<std::string> text = files.read(path);
    if (!text) {
        throw Error("cannot read the file '" + path + "'");
    }
    jsonc::Document doc(*text, path);
    const json& value = doc.value();
    if (!value.is_object()) {
        throw Error(path + ": expected an object, as in every Flukt file");
    }
    if (value.value("kind", json()) != "vehicle") {
        const json* ref = jsonc::lookup(value, "/vehicle");
        if (ref != nullptr && (ref->is_string() || (ref->is_object() && ref->contains("file")))) {
            throw Error(path + " is a scenario: adopt the vehicle file it flies instead");
        }
    }
    std::vector<Problem> problems;
    if (const std::optional<Extension> e = read_extension(value, problems)) {
        if (e->template_name == t.name) {
            throw Error(path + " is made from the template " + t.name + " already");
        }
        throw Error(path + " is made from the template " + e->template_name +
                    "; Rigg cannot move a design to another template yet");
    }
    const Fit fit = check_fit(t, value);
    if (!fit.fits()) {
        std::string message = path + " does not fit the template " + t.name + ":";
        for (const Problem& p : fit.problems) {
            message += "\n  " + (p.at.empty() ? "" : p.where() + ": ") + p.message;
        }
        throw Error(message);
    }
    doc.set(extension_pointer, json{{"template", t.name}, {"version", t.version}});
    files.write(path, doc.text());
}

} // namespace rigg
