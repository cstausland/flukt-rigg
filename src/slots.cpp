// Filling slots and importing tables (include/rigg/slots.hpp).

#include <rigg/design.hpp>
#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/slots.hpp>

#include <flukt/core/error.hpp>
#include <flukt/core/units.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <locale>
#include <sstream>

namespace rigg {

namespace {

std::string trim(std::string_view s) {
    std::size_t a = 0;
    std::size_t b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) {
        ++a;
    }
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) {
        --b;
    }
    return std::string(s.substr(a, b - a));
}

bool parse_number(std::string_view text, double& out) {
    std::string s = trim(text);
    if (!s.empty() && s[0] == '+') {
        s.erase(0, 1);
    }
    if (s.empty()) {
        return false;
    }
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    return ec == std::errc() && end == s.data() + s.size() && std::isfinite(out);
#else
    // Libraries without std::from_chars for floating point (Apple's, before LLVM 20): a stream
    // in the classic locale, so that the decimal point is always '.'.
    std::istringstream in(s);
    in.imbue(std::locale::classic());
    in >> out;
    return !in.fail() && in.peek() == std::char_traits<char>::eof() && std::isfinite(out);
#endif
}

std::string lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return s;
}

/// A name of a variable: letters, digits, '_' and '.', not starting with a digit or a dot.
bool is_name(const std::string& s) {
    if (s.empty() || (s[0] >= '0' && s[0] <= '9') || s[0] == '.') {
        return false;
    }
    return std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
    });
}

/// x to twelve significant digits.
double round12(double x) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.12g", x);
    return std::strtod(buffer, nullptr);
}

std::string number(double x) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.6g", x);
    return buffer;
}

std::string join(const std::vector<std::string>& items, const std::string& last_separator = " and ") {
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += i + 1 == items.size() ? last_separator : ", ";
        }
        out += items[i];
    }
    return out;
}

/// A vehicle file made from a template, opened for editing.
struct Design {
    jsonc::Document doc;
    const Template* t;
    std::string folder;
};

Design open_design(const std::string& path, const Catalogue& catalogue, const Files& files) {
    const std::optional<std::string> text = files.read(path);
    if (!text) {
        throw Error("cannot read the file '" + path + "'");
    }
    jsonc::Document doc(*text, path);
    const json& v = doc.value();
    if (!v.is_object()) {
        throw Error(path + ": expected an object, as in every Flukt file");
    }
    std::vector<Problem> problems;
    const std::optional<Extension> e = read_extension(v, problems);
    if (!e) {
        const json* ref = jsonc::lookup(v, "/vehicle");
        if (ref != nullptr && (ref->is_string() || (ref->is_object() && ref->contains("file")))) {
            throw Error(path + " is a scenario: give the vehicle file it flies");
        }
        throw Error(path + " is not made from a template: it has no extension flukt.rigg (rigg check says which "
                           "templates it fits, and rigg adopt marks it as made from one)");
    }
    if (!problems.empty()) {
        throw Error(path + ": " + problems.front().where() + ": " + problems.front().message);
    }
    const Template* t = catalogue.find(e->template_name);
    if (t == nullptr) {
        throw Error(path + " is made from the template " + e->template_name + ", which Rigg does not know");
    }
    return Design{std::move(doc), t, parent_folder(path)};
}

const Slot& find_slot(const Template& t, const std::string& name) {
    if (const Slot* s = t.find_slot(name)) {
        return *s;
    }
    std::vector<std::string> names;
    for (const Slot& s : t.slots) {
        names.push_back(s.name);
    }
    const std::string close = flukt::closest_match(name, names);
    throw Error("the template " + t.name + " has no slot \"" + name + "\"" +
                (close.empty() ? "" : "; did you mean \"" + close + "\"?") + " (rigg template " + t.name +
                " lists them)");
}

/// The slot's place below "/setup" ("/variables/cd"), where modes and phases change it; empty
/// for a slot elsewhere.
std::string setup_rest(const Slot& slot) {
    return slot.at.compare(0, 7, "/setup/") == 0 ? slot.at.substr(6) : std::string();
}

/// The slot's name if it is a variable of the setup, as most slots are.
std::string slot_variable(const Slot& slot) {
    const std::string prefix = "/setup/variables/";
    if (slot.at.compare(0, prefix.size(), prefix) == 0) {
        const std::vector<std::string> tokens = jsonc::split_pointer(slot.at);
        if (tokens.size() == 3) {
            return tokens[2];
        }
    }
    return {};
}

/// The places to fill a slot at.
std::vector<std::string> fill_places(const json& v, const Slot& slot, const FillPlace& where) {
    if (where.mode.empty() && where.phase.empty()) {
        if (!where.profile.empty()) {
            throw Error("a profile is given with a phase: --profile goes with --phase");
        }
        return {slot.at};
    }
    if (!where.mode.empty() && !where.phase.empty()) {
        throw Error("give a mode or a phase, not both");
    }
    const std::string rest = setup_rest(slot);
    if (rest.empty()) {
        throw Error("the slot " + slot.name + " is at " + jsonc::describe_pointer(slot.at) +
                    ", which modes and phases do not change");
    }
    if (!where.mode.empty()) {
        const json* modes = jsonc::lookup(v, "/modes");
        if (modes == nullptr || !modes->is_object() || !modes->contains(where.mode)) {
            std::vector<std::string> names;
            if (modes != nullptr && modes->is_object()) {
                for (const auto& [name, mode] : modes->items()) {
                    names.push_back(name);
                }
            }
            throw Error("the vehicle has no mode \"" + where.mode + "\"" +
                        (names.empty() ? "" : "; its modes: " + join(names)));
        }
        return {"/modes/" + jsonc::escape_token(where.mode) + rest};
    }
    std::vector<std::string> out;
    const json* profiles = jsonc::lookup(v, "/profiles");
    bool profile_found = where.profile.empty();
    if (profiles != nullptr && profiles->is_object()) {
        for (const auto& [name, profile] : profiles->items()) {
            if (!where.profile.empty() && name != where.profile) {
                continue;
            }
            profile_found = true;
            if (!profile.is_object() || !profile.contains("phases") || !profile.at("phases").is_array()) {
                continue;
            }
            const json& phases = profile.at("phases");
            for (std::size_t i = 0; i < phases.size(); ++i) {
                if (phases[i].is_object() && phases[i].value("name", json()) == where.phase) {
                    out.push_back("/profiles/" + jsonc::escape_token(name) + "/phases/" + std::to_string(i) + rest);
                }
            }
        }
    }
    if (!profile_found) {
        throw Error("the vehicle has no profile \"" + where.profile + "\"");
    }
    if (out.empty()) {
        throw Error("the vehicle has no phase named \"" + where.phase + "\"" +
                    (where.profile.empty() ? " in its profiles" : " in the profile " + where.profile));
    }
    return out;
}

/// The variables of the mode or phase a place belongs to ("/modes/parachute/variables").
std::string place_variables(const std::string& place, const Slot& slot) {
    const std::string rest = setup_rest(slot);
    if (place == slot.at || rest.empty()) {
        return "/setup/variables";
    }
    return place.substr(0, place.size() - rest.size()) + "/variables";
}

/// Checks that `value` can fill the slot at a place. Returns the table's definition if the
/// value names a table.
std::optional<json> check_value(const json& v, const Slot& slot, const json& value, const std::string& variables) {
    if (value.is_number()) {
        return std::nullopt;
    }
    if (flukt::has_unit(value)) {
        try {
            (void)flukt::number_in(value, slot.unit, slot.name);
        } catch (const flukt::Error& e) {
            throw Error("the slot " + slot.name + ": " + e.what());
        }
        return std::nullopt;
    }
    if (!value.is_string()) {
        throw Error("fill a slot with a table's ID, a variable's name or a number");
    }
    const std::string name = value.get<std::string>();
    if (!is_name(name)) {
        throw Error("fill a slot with a table's ID, a variable's name or a number, not \"" + name + "\"");
    }
    if (name == slot_variable(slot)) {
        throw Error("the slot " + slot.name + " cannot be filled with itself");
    }
    const json* def = jsonc::lookup(v, variables + "/" + jsonc::escape_token(name));
    if (def == nullptr) {
        def = jsonc::lookup(v, "/setup/variables/" + jsonc::escape_token(name));
    }
    if (def == nullptr) {
        std::vector<std::string> tables;
        if (const json* vars = jsonc::lookup(v, "/setup/variables"); vars != nullptr && vars->is_object()) {
            for (const auto& [n, d] : vars->items()) {
                if (d.is_object() && d.contains("table")) {
                    tables.push_back(n);
                }
            }
        }
        const std::string close = flukt::closest_match(name, tables);
        throw Error("the vehicle has no variable \"" + name + "\"" +
                    (close.empty() ? "" : "; did you mean \"" + close + "\"?") + " (rigg import adds tables)");
    }
    if (def->is_object() && def->contains("table")) {
        if (slot.inputs.empty()) {
            throw Error("the slot " + slot.name + " takes a single value, not a table");
        }
        const json inputs = def->contains("inputs") ? def->at("inputs") : json::array();
        if (inputs != json(slot.inputs)) {
            std::vector<std::string> given;
            if (inputs.is_array()) {
                for (const json& i : inputs) {
                    given.push_back(i.is_string() ? i.get<std::string>() : i.dump());
                }
            }
            throw Error("the table " + name + " is over " + (given.empty() ? "no variable" : join(given)) +
                        ", but the slot " + slot.name + " is over " + join(slot.inputs));
        }
        return *def;
    }
    if (def->is_number() || flukt::has_unit(*def) || def->is_string()) {
        return std::nullopt;  // A number, or an expression, which Rigg does not check.
    }
    throw Error("the variable " + name + " is not a table, a number or an expression");
}

/// The range of a table's input: from the table in the file, or from its own axes.
std::optional<std::pair<double, double>> table_range(const json& def, const std::string& folder, const Files& files) {
    const json& table = def.at("table");
    if (table.is_string()) {
        const std::string path = join_path(folder, table.get<std::string>());
        const std::optional<std::string> text = files.read(path);
        if (!text) {
            return std::nullopt;
        }
        try {
            const Table1 t = read_csv_table(*text, path, "", "");
            return std::make_pair(t.inputs.front(), t.inputs.back());
        } catch (const Error&) {
            return std::nullopt;
        }
    }
    if (table.is_object() && table.contains("axes") && table.at("axes").is_array() && !table.at("axes").empty()) {
        const json& axis = table.at("axes")[0];
        if (axis.is_array() && !axis.empty() && axis.front().is_number() && axis.back().is_number()) {
            return std::make_pair(axis.front().get<double>(), axis.back().get<double>());
        }
    }
    return std::nullopt;
}

/// Narrows the vehicle's envelope for the slot's input to a table's range, where it is wider.
std::vector<std::string> narrow_envelope(jsonc::Document& doc, const Slot& slot, std::pair<double, double> range,
                                         const std::string& id) {
    std::vector<std::string> changes;
    if (slot.inputs.size() != 1 || slot.inputs[0] == "time") {
        return changes;
    }
    const std::string input = slot.inputs[0];
    const std::string at = "/envelope/" + jsonc::escape_token(input);
    const auto side = [&](const char* key, double limit, bool upper) {
        // Read before the edit, which replaces the document's value.
        const json* found = jsonc::lookup(doc.value(), at + "/" + key);
        if (found != nullptr && !found->is_number()) {
            return;  // A value with a unit: left as it is.
        }
        const std::optional<double> old = found != nullptr ? std::optional<double>(found->get<double>()) : std::nullopt;
        // A missing lower limit is added only above zero: Mach numbers and times start there.
        const bool narrower = old ? (upper ? limit < *old : limit > *old) : (upper || limit > 0.0);
        if (!narrower) {
            return;
        }
        doc.set(at + "/" + key, limit);
        changes.push_back("envelope " + input + ": " + key + " " + (old ? number(*old) + " to " : "") + number(limit) +
                          ", where the table " + id + " " + (upper ? "ends" : "begins"));
    };
    side("min", range.first, false);
    side("max", range.second, true);
    return changes;
}

/// Fills the slot in the open document; validates everything before it changes anything.
FillResult fill_in(Design& d, const Slot& slot, const json& value, const FillPlace& where, const Files& files,
                   std::optional<std::pair<double, double>> known_range = std::nullopt) {
    const std::vector<std::string> places = fill_places(d.doc.value(), slot, where);
    std::optional<json> table;
    for (const std::string& place : places) {
        table = check_value(d.doc.value(), slot, value, place_variables(place, slot));
    }
    FillResult r;
    for (const std::string& place : places) {
        d.doc.set(place, value);
        r.places.push_back(place);
    }
    if (table) {
        const auto range = known_range ? known_range : table_range(*table, d.folder, files);
        if (range) {
            r.changes = narrow_envelope(d.doc, slot, *range, value.get<std::string>());
        }
    }
    return r;
}

/// The ID of a table from its file's name: "tunnel.csv" for the slot cna is "cna_tunnel".
std::string default_id(const std::string& slot, const std::string& path) {
    std::string stem = path.substr(path.find_last_of("/\\") == std::string::npos ? 0 : path.find_last_of("/\\") + 1);
    if (const std::size_t dot = stem.rfind('.'); dot != std::string::npos && dot > 0) {
        stem.resize(dot);
    }
    for (char& c : stem) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
            c = '_';
        }
    }
    if (stem.size() > slot.size() && lower(stem).compare(0, slot.size(), slot) == 0) {
        return stem;
    }
    return slot + "_" + stem;
}

double vehicle_reference(const json& v, const char* key, const char* unit) {
    const std::string at = std::string("/setup/vehicle/") + key;
    const json* value = jsonc::lookup(v, at);
    if (value == nullptr || !(value->is_number() || flukt::has_unit(*value))) {
        throw Error(std::string("the vehicle's ") + (std::string(key) == "reference_area" ? "reference area" : "reference length") +
                    " (" + jsonc::describe_pointer(at) + ") is not a number, so Rigg cannot convert coefficients to it");
    }
    try {
        return flukt::number_in(*value, unit, jsonc::describe_pointer(at));
    } catch (const flukt::Error& e) {
        throw Error(e.what());
    }
}

flukt::Conversion unit_conversion(const std::string& from, const std::string& to, const std::string& what) {
    try {
        return flukt::conversion(from, to);
    } catch (const flukt::Error& e) {
        throw Error(what + ": " + e.what());
    }
}

} // namespace

double parse_quantity(const std::string& text, const std::string& target, const std::string& default_unit,
                      const std::string& what) {
    const std::string t = trim(text);
    const std::size_t end = t.find_first_of(" 	");
    double x = 0.0;
    if (!parse_number(t.substr(0, end), x)) {
        throw Error(what + ": expected a number, with a unit if it is not in " + (target.empty() ? "1" : target) +
                    ", such as \"200 cm^2\"; not \"" + text + "\"");
    }
    const std::string unit = end == std::string::npos ? (default_unit.empty() ? target : default_unit)
                                                       : trim(std::string_view(t).substr(end));
    try {
        return flukt::convert(x, unit, target);
    } catch (const flukt::Error& e) {
        throw Error(what + ": " + e.what());
    }
}

Table1 read_csv_table(const std::string& text, const std::string& source, const std::string& input_column,
                      const std::string& value_column, const std::string& preferred) {
    std::vector<std::string> header;
    std::vector<std::vector<double>> rows;
    std::vector<int> row_lines;
    int line_number = 0;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        const std::string line = trim(std::string_view(text).substr(start, end - start));
        start = end + 1;
        ++line_number;
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> fields;
        std::size_t f = 0;
        while (f <= line.size()) {
            const std::size_t comma = std::min(line.find(',', f), line.size());
            fields.push_back(trim(std::string_view(line).substr(f, comma - f)));
            f = comma + 1;
        }
        std::vector<double> numbers(fields.size());
        bool all_numbers = true;
        for (std::size_t i = 0; i < fields.size(); ++i) {
            all_numbers = all_numbers && parse_number(fields[i], numbers[i]);
        }
        if (header.empty() && rows.empty()) {
            if (!all_numbers) {
                header = fields;
                continue;
            }
            for (std::size_t i = 0; i < fields.size(); ++i) {
                header.push_back("column " + std::to_string(i + 1));
            }
        }
        if (fields.size() != header.size()) {
            throw Error(source + ":" + std::to_string(line_number) + ": expected " + std::to_string(header.size()) +
                        " columns, found " + std::to_string(fields.size()));
        }
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (!parse_number(fields[i], numbers[i])) {
                throw Error(source + ":" + std::to_string(line_number) + ": \"" + fields[i] + "\" is not a number");
            }
        }
        rows.push_back(std::move(numbers));
        row_lines.push_back(line_number);
    }
    if (header.size() < 2) {
        throw Error(source + ": expected a table with a column of inputs and a column of values");
    }
    const auto column = [&](const std::string& name) -> std::size_t {
        for (std::size_t i = 0; i < header.size(); ++i) {
            if (header[i] == name) {
                return i;
            }
        }
        throw Error(source + ": there is no column \"" + name + "\"; the columns are " + join(header));
    };
    const std::size_t in = input_column.empty() ? 0 : column(input_column);
    std::size_t out = 0;
    if (!value_column.empty()) {
        out = column(value_column);
    } else {
        std::size_t found = header.size();
        for (std::size_t i = 0; i < header.size(); ++i) {
            if (!preferred.empty() && lower(header[i]) == lower(preferred) && i != in) {
                found = i;
            }
        }
        if (found == header.size()) {
            if (header.size() != 2) {
                throw Error(source + ": which column are the values? The columns are " + join(header, " and ") +
                            "; name one");
            }
            found = in == 0 ? 1 : 0;
        }
        out = found;
    }
    if (out == in) {
        throw Error(source + ": the inputs and the values are the same column, \"" + header[in] + "\"");
    }
    if (rows.size() < 2) {
        throw Error(source + ": a table needs at least two rows");
    }
    Table1 t;
    t.input_column = header[in];
    t.value_column = header[out];
    for (std::size_t r = 0; r < rows.size(); ++r) {
        if (r > 0 && !(rows[r][in] > rows[r - 1][in])) {
            throw Error(source + ":" + std::to_string(row_lines[r]) + ": the inputs must increase, but " +
                        number(rows[r][in]) + " comes after " + number(rows[r - 1][in]));
        }
        t.inputs.push_back(rows[r][in]);
        t.values.push_back(rows[r][out]);
    }
    return t;
}

namespace {

/// Checks that an object of options has only known keys, with the closest for a wrong one.
void check_option_keys(const json& j, const std::vector<std::string>& known, const std::string& what) {
    if (!j.is_object()) {
        throw Error(what + ": expected an object of options");
    }
    for (const auto& [key, value] : j.items()) {
        if (std::find(known.begin(), known.end(), key) == known.end()) {
            const std::string close = flukt::closest_match(key, known);
            throw Error(what + ": unknown option \"" + key + "\"" + (close.empty() ? "" : "; did you mean \"" + close + "\"?"));
        }
    }
}

std::string option_text(const json& j, const char* key, const std::string& what) {
    if (!j.contains(key) || j.at(key).is_null()) {
        return {};
    }
    if (!j.at(key).is_string()) {
        throw Error(what + ": \"" + key + "\" is text");
    }
    return j.at(key).get<std::string>();
}

bool option_flag(const json& j, const char* key, const std::string& what) {
    if (!j.contains(key) || j.at(key).is_null()) {
        return false;
    }
    if (!j.at(key).is_boolean()) {
        throw Error(what + ": \"" + key + "\" is true or false");
    }
    return j.at(key).get<bool>();
}

/// A length or an area: a number in `si`, or text with a unit.
std::optional<double> option_quantity(const json& j, const char* key, const std::string& si, const std::string& what) {
    if (!j.contains(key) || j.at(key).is_null()) {
        return std::nullopt;
    }
    const json& v = j.at(key);
    if (v.is_number()) {
        return v.get<double>();
    }
    if (v.is_string()) {
        return parse_quantity(v.get<std::string>(), si, si, what + ": \"" + key + "\"");
    }
    throw Error(what + ": \"" + key + "\" is a number in " + si + ", or text with a unit");
}

} // namespace

FillPlace FillPlace::from_json(const json& j) {
    const std::string what = "where to fill";
    if (j.is_null()) {
        return {};
    }
    check_option_keys(j, {"phase", "profile", "mode"}, what);
    return FillPlace{option_text(j, "mode", what), option_text(j, "phase", what), option_text(j, "profile", what)};
}

json FillResult::to_json() const {
    return {{"places", places}, {"changes", changes}};
}

ImportOptions ImportOptions::from_json(const json& j) {
    const std::string what = "import";
    check_option_keys(j, {"slot", "id", "column", "input_column", "unit", "input_unit", "reference_area", "reference_length",
                          "per", "origin", "forward", "out_of_range", "place", "overwrite", "fill", "phase", "profile",
                          "mode"},
                      what);
    ImportOptions o;
    o.slot = option_text(j, "slot", what);
    if (o.slot.empty()) {
        throw Error(what + ": \"slot\", the slot the table is for, is required");
    }
    o.id = option_text(j, "id", what);
    o.value_column = option_text(j, "column", what);
    o.input_column = option_text(j, "input_column", what);
    o.convention.unit = option_text(j, "unit", what);
    o.convention.input_unit = option_text(j, "input_unit", what);
    o.convention.reference_area = option_quantity(j, "reference_area", "m^2", what);
    o.convention.reference_length = option_quantity(j, "reference_length", "m", what);
    if (const std::string per = option_text(j, "per", what); !per.empty()) {
        if (per == "L/V") {
            o.convention.rate_divisor = 1.0;
        } else if (per != "L/(2V)" && per != "L/2V") {
            throw Error(what + ": \"per\" is \"L/V\" or \"L/(2V)\", not \"" + per + "\"");
        }
    }
    o.convention.origin = option_quantity(j, "origin", "m", what).value_or(0.0);
    o.convention.forward = option_flag(j, "forward", what);
    if (const std::string range = option_text(j, "out_of_range", what); !range.empty()) {
        o.out_of_range = range;
    }
    if (const std::string place = option_text(j, "place", what); !place.empty()) {
        if (place == "inline") {
            o.place = Place::inline_table;
        } else if (place == "file") {
            o.place = Place::file;
        } else if (place != "automatic") {
            throw Error(what + ": \"place\" is \"automatic\", \"inline\" or \"file\", not \"" + place + "\"");
        }
    }
    o.overwrite = option_flag(j, "overwrite", what);
    o.fill = option_flag(j, "fill", what);
    o.where = FillPlace{option_text(j, "mode", what), option_text(j, "phase", what), option_text(j, "profile", what)};
    if (!o.fill && (!o.where.mode.empty() || !o.where.phase.empty() || !o.where.profile.empty())) {
        throw Error(what + ": \"phase\", \"profile\" and \"mode\" say where \"fill\" fills the slot");
    }
    return o;
}

json ImportResult::to_json() const {
    return {{"id", id},       {"file", file},           {"points", points},           {"input", input},
            {"input_min", input_min}, {"input_max", input_max}, {"conversions", conversions}, {"filled", filled.to_json()}};
}

FillResult fill(const std::string& path, const std::string& slot, const json& value, const Catalogue& catalogue,
                Files& files, const FillPlace& where) {
    Design d = open_design(path, catalogue, files);
    const Slot& s = find_slot(*d.t, slot);
    FillResult r = fill_in(d, s, value, where, files);
    files.write(path, d.doc.text());
    return r;
}

FillResult unfill(const std::string& path, const std::string& slot, const Catalogue& catalogue, Files& files,
                  const FillPlace& where) {
    if (where.mode.empty() && where.phase.empty()) {
        throw Error("a slot cannot be emptied in the setup: the layout reads it. Give the mode or the phase "
                    "whose own filling of it to remove");
    }
    Design d = open_design(path, catalogue, files);
    const Slot& s = find_slot(*d.t, slot);
    FillResult r;
    for (const std::string& place : fill_places(d.doc.value(), s, where)) {
        if (d.doc.contains(place)) {
            d.doc.remove(place);
            r.places.push_back(place);
            // A mode's or a phase's "variables" left empty goes too.
            const std::string parent = place.substr(0, place.rfind('/'));
            if (const json* left = jsonc::lookup(d.doc.value(), parent); left != nullptr && left->is_object() &&
                                                                          left->empty() && parent != "/setup/variables") {
                d.doc.remove(parent);
            }
        }
    }
    if (r.places.empty()) {
        throw Error("the slot " + slot + " is not filled in " +
                    (where.mode.empty() ? "the phase " + where.phase : "the mode " + where.mode) + " itself");
    }
    files.write(path, d.doc.text());
    return r;
}

ImportResult import_table(const std::string& path, const std::string& table_path, const Catalogue& catalogue,
                          Files& files, const ImportOptions& options) {
    Design d = open_design(path, catalogue, files);
    const Slot& slot = find_slot(*d.t, options.slot);
    if (slot.inputs.empty()) {
        throw Error("the slot " + slot.name + " takes a single value: fill it with rigg fill " + path + " " + slot.name +
                    " <value>");
    }
    if (slot.inputs.size() != 1) {
        throw Error("Rigg imports tables of one input, but the slot " + slot.name + " is over " + join(slot.inputs));
    }
    if (options.out_of_range != "clamp" && options.out_of_range != "linear" && options.out_of_range != "error") {
        throw Error("out of range: expected \"clamp\", \"linear\" or \"error\", not \"" + options.out_of_range + "\"");
    }
    const std::optional<std::string> text = files.read(table_path);
    if (!text) {
        throw Error("cannot read the file '" + table_path + "'");
    }
    Table1 table = read_csv_table(*text, table_path, options.input_column, options.value_column, slot.name);

    // The ID.
    const std::string id = options.id.empty() ? default_id(slot.name, table_path) : options.id;
    if (!is_name(id)) {
        throw Error("a table's ID is a variable's name: letters, digits, '_' and '.', not starting with a digit; not \"" +
                    id + "\"");
    }
    for (const Slot& other : d.t->slots) {
        if (slot_variable(other) == id) {
            throw Error("the ID " + id + " is the name of a slot; choose another with --id");
        }
    }
    const std::string at = "/setup/variables/" + jsonc::escape_token(id);
    const bool exists = d.doc.contains(at);
    if (exists && !options.overwrite) {
        throw Error("the vehicle has a variable " + id + " already; choose another ID with --id, or replace it with "
                    "--overwrite");
    }

    // The conversions.
    ImportResult r;
    r.id = id;
    const Convention& c = options.convention;
    if (!c.input_unit.empty()) {
        std::string si;
        try {
            si = flukt::si_unit(flukt::unit_of(c.input_unit));
        } catch (const flukt::Error& e) {
            throw Error(std::string("the input's unit: ") + e.what());
        }
        const flukt::Conversion in = unit_conversion(c.input_unit, si, "the input's unit");
        for (double& x : table.inputs) {
            x = in(x);
        }
        if (!in.identity()) {
            r.conversions.push_back("inputs from " + c.input_unit + " to " + (si.empty() ? "1" : si));
        }
    }
    const std::string given = c.unit.empty() ? slot.unit : c.unit;
    const bool per_rate = slot.kind == SlotKind::damping_coefficient || slot.kind == SlotKind::rate_force_coefficient;
    const bool coefficient = slot.kind == SlotKind::force_coefficient || slot.kind == SlotKind::moment_coefficient || per_rate;
    if (c.rate_divisor != 2.0 && !per_rate) {
        throw Error("a rate's normalisation is for damping and rate coefficients, and the slot " + slot.name +
                    " is not one");
    }
    if (c.rate_divisor != 2.0 && c.rate_divisor != 1.0) {
        throw Error("damping and rate coefficients are per omega L / V or per omega L / (2 V)");
    }
    if ((c.reference_area || c.reference_length) && !coefficient) {
        throw Error("a reference area or length is for coefficients, and the slot " + slot.name + " is not one");
    }
    if ((c.origin != 0.0 || c.forward) && slot.kind != SlotKind::position) {
        throw Error("an origin and a direction are for positions, and the slot " + slot.name + " is not one");
    }
    if (slot.kind == SlotKind::position) {
        const flukt::Conversion to_m = unit_conversion(given, "m", "the values' unit");
        for (double& x : table.values) {
            x = c.origin + (c.forward ? -1.0 : 1.0) * to_m(x);
        }
        if (given != "m") {
            r.conversions.push_back("values from " + given + " to m");
        }
        if (c.origin != 0.0 || c.forward) {
            r.conversions.push_back(std::string("positions measured ") + (c.forward ? "forward" : "aft") + " from " +
                                    number(c.origin) + " m aft of the reference point, to aft of the reference point");
        }
    } else {
        const flukt::Conversion conv = unit_conversion(given, slot.unit, "the values' unit");
        for (double& x : table.values) {
            x = conv(x);
        }
        if (!conv.identity()) {
            r.conversions.push_back("values from " + given + " to " + slot.unit);
        }
    }
    if (coefficient && (c.reference_area || c.reference_length || c.rate_divisor != 2.0)) {
        const double s = vehicle_reference(d.doc.value(), "reference_area", "m^2");
        const double l = vehicle_reference(d.doc.value(), "reference_length", "m");
        const double sg = c.reference_area.value_or(s);
        const double lg = c.reference_length.value_or(l);
        double factor = sg / s;
        if (sg != s) {
            r.conversions.push_back("reference area " + number(sg) + " m^2 to " + number(s) + " m^2");
        }
        if (slot.kind == SlotKind::moment_coefficient || per_rate) {
            // A force per omega L / (k V) has one length in its normalisation; a moment one
            // more, and a damping moment both.
            factor *= lg / l;
            if (slot.kind == SlotKind::damping_coefficient) {
                factor *= lg / l;
            }
            if (per_rate) {
                factor *= 2.0 / c.rate_divisor;
            }
            if (lg != l) {
                r.conversions.push_back("reference length " + number(lg) + " m to " + number(l) + " m");
            }
        } else if (c.reference_length) {
            throw Error("a reference length is for moment, damping and rate coefficients, and the slot " + slot.name +
                        " is a force coefficient");
        }
        if (c.rate_divisor == 1.0) {
            r.conversions.push_back(std::string(slot.kind == SlotKind::damping_coefficient ? "damping" : "values") +
                                    " per omega L / V to per omega L / (2 V)");
        }
        for (double& x : table.values) {
            x *= factor;
        }
    }

    // The table, in the vehicle file or in a file beside it.
    r.points = table.inputs.size();
    r.input = slot.inputs[0];
    r.input_min = table.inputs.front();
    r.input_max = table.inputs.back();
    const bool in_file = options.place == ImportOptions::Place::file ||
                         (options.place == ImportOptions::Place::automatic && table.inputs.size() > 10);
    std::string comment = "Imported by Rigg from " + relative_path(table_path, d.folder) + " for the slot " + slot.name +
                          (r.conversions.empty() ? "." : "; converted: " + join(r.conversions, "; ") + ".");
    // Converted values to twelve significant digits, far below any data's accuracy.
    for (std::vector<double>* column : {&table.inputs, &table.values}) {
        for (double& x : *column) {
            x = round12(x);
        }
    }
    jsonc::ordered_json def = jsonc::ordered_json::object();
    std::string csv;
    if (in_file) {
        r.file = "data/" + id + ".csv";
        if (files.exists(join_path(d.folder, r.file)) && !options.overwrite) {
            throw Error("the file " + join_path(d.folder, r.file) + " is there already; choose another ID with --id, or "
                        "replace it with --overwrite");
        }
        def["table"] = r.file;
        const std::string input = slot.inputs[0].substr(slot.inputs[0].find_last_of('.') == std::string::npos
                                                            ? 0
                                                            : slot.inputs[0].find_last_of('.') + 1);
        csv = "# " + comment + "\n" + input + "," + id + "\n";
        for (std::size_t i = 0; i < table.inputs.size(); ++i) {
            csv += json(table.inputs[i]).dump() + "," + json(table.values[i]).dump() + "\n";
        }
        comment = "Imported by Rigg for the slot " + slot.name + "; the file says from where.";
    } else {
        jsonc::ordered_json inline_table = jsonc::ordered_json::object();
        inline_table["axes"] = jsonc::ordered_json::array({table.inputs});
        inline_table["values"] = table.values;
        def["table"] = inline_table;
    }
    def["inputs"] = slot.inputs;
    def["out_of_range"] = options.out_of_range;
    d.doc.set_ordered(at, def, comment);

    if (options.fill) {
        r.filled = fill_in(d, slot, id, options.where, files, std::make_pair(r.input_min, r.input_max));
    }
    if (in_file) {
        files.write(join_path(d.folder, r.file), csv);
    }
    files.write(path, d.doc.text());
    return r;
}

} // namespace rigg
