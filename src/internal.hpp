#pragma once

// What the library's own sources share and the public headers do not show: opening a design
// for editing and filling its slots (src/slots.cpp), and the built-in methods
// (src/generate.cpp).

#include <rigg/design.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/slots.hpp>
#include <rigg/templates.hpp>

#include "rocket.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rigg::detail {

/// A vehicle file made from a template, opened for editing.
struct Design {
    jsonc::Document doc;
    const Template* t;
    std::string folder;
};

/// Opens a vehicle file made from a template. Throws rigg::Error saying why if it cannot be
/// read, is not made from a template, or its template is unknown.
[[nodiscard]] Design open_design(const std::string& path, const Catalogue& catalogue, const Files& files);

/// The template's slot of that name. Throws rigg::Error, with the closest name, if none.
[[nodiscard]] const Slot& find_slot(const Template& t, const std::string& name);

/// The slot's name if it is a variable of the setup, as most slots are; empty otherwise.
[[nodiscard]] std::string slot_variable(const Slot& slot);

/// The places to fill a slot at: in the setup, a mode, or a phase of every profile with it.
[[nodiscard]] std::vector<std::string> fill_places(const json& v, const Slot& slot, const FillPlace& where);

/// The variables of the mode or phase a place belongs to ("/modes/parachute/variables").
[[nodiscard]] std::string place_variables(const std::string& place, const Slot& slot);

/// Checks that `value` can fill the slot at a place. Returns the table's definition if the
/// value names a table.
std::optional<json> check_value(const json& v, const Slot& slot, const json& value, const std::string& variables);

/// Narrows the vehicle's envelope for the slot's input to a table's range, where it is wider.
std::vector<std::string> narrow_envelope(jsonc::Document& doc, const Slot& slot, std::pair<double, double> range,
                                         const std::string& id);

/// Fills the slot in the open document; validates everything before it changes anything.
FillResult fill_in(Design& d, const Slot& slot, const json& value, const FillPlace& where, const Files& files,
                   std::optional<std::pair<double, double>> known_range = std::nullopt);

/// The vehicle's reference area or length ("reference_area", "m^2"). Throws rigg::Error if it
/// is not a number.
[[nodiscard]] double vehicle_reference(const json& v, const char* key, const char* unit);

/// x to twelve significant digits.
[[nodiscard]] double round12(double x);
/// A number for a message.
[[nodiscard]] std::string number(double x);
/// "a, b and c".
[[nodiscard]] std::string join(const std::vector<std::string>& items, const std::string& last_separator = " and ");
/// A variable's name: letters, digits, '_' and '.', not starting with a digit or a dot.
[[nodiscard]] bool is_name(const std::string& s);

/// One thing a built-in method computes.
struct MethodOutput {
    enum class Kind {
        table,       ///< A table over `input`.
        expression,  ///< An expression of other outputs (`needs`) and the vehicle's variables.
        number
    };
    std::string name;
    Kind kind = Kind::table;
    std::string input;
    std::string unit;
    std::string description;
    /// The other outputs an expression refers to, as {name} in it.
    std::vector<std::string> needs;
};

/// A method Rigg has built in (docs/methods.md).
struct BuiltinMethod {
    std::string name;
    std::string title;
    std::vector<MethodOutput> outputs;
    /// The inputs' keys it reads, for the record of what it was made from.
    std::vector<std::string> uses;
    bool reference_area = false;
    bool reference_length = false;
    /// What the inputs must have for it.
    rocket::Needs needs;

    [[nodiscard]] const MethodOutput* find_output(std::string_view output) const;
};

[[nodiscard]] const std::vector<BuiltinMethod>& builtin_methods();
[[nodiscard]] const BuiltinMethod* find_builtin_method(std::string_view name);

/// Whether what a method made is up to date: "up to date"; "outdated", made from other
/// inputs; "changed", a variable or file changed since; "missing", one is gone; "unknown",
/// a method the template does not have.
struct GeneratedStatus {
    std::string method;
    std::string state;
    std::vector<std::string> details;

    [[nodiscard]] json to_json() const;
};

/// The status of each method the extension has a record of.
[[nodiscard]] std::vector<GeneratedStatus> generated_status(const json& vehicle, const Extension& e, const Template& t,
                                                            const std::string& folder, const Files& files);

/// One limit of a built-in warning.
struct WarningSetting {
    std::string name;
    /// Its unit, for a number; empty for a name, such as a phase's.
    std::string unit;
    json default_value;
};

/// A warning Rigg has built in (docs/user_guide.md, "Warnings").
struct BuiltinWarning {
    std::string name;
    std::string title;
    /// The slots it reads.
    std::vector<std::string> slots;
    std::vector<WarningSetting> settings;
    /// Whether it needs a flight (rigg check --run).
    bool flies = false;
};

[[nodiscard]] const std::vector<BuiltinWarning>& builtin_warnings();
[[nodiscard]] const BuiltinWarning* find_builtin_warning(std::string_view name);

/// A warning's limits: the warning's defaults, changed by `given` (true, or an object of
/// limits) over `base`. Throws flukt::ConfigError at `where` for limits it does not have.
[[nodiscard]] json warning_settings(const BuiltinWarning& w, const json& given, const json& base, const std::string& where);

/// The warnings for a design: the template's, changed or turned off by the extension's
/// `warnings`. Mistakes in those are problems.
[[nodiscard]] std::vector<TemplateWarning> design_warnings(const Template& t, const json& extension_warnings,
                                                           std::vector<Problem>& problems);

/// The phase whose end a flight is to note the speed at, for the speed leaving the rail;
/// empty if none.
[[nodiscard]] std::string warning_phase(const std::vector<TemplateWarning>& warnings);

/// What one warning found: "ok", "warning" or "not checked", and what it means.
struct WarningResult {
    std::string warning;
    std::string title;
    std::string state;
    std::string message;
    std::optional<double> value;

    [[nodiscard]] json to_json() const;
};

/// Checks the design against its warnings: from the slots' tables in the vehicle's setup,
/// and the flights in Flukt's report (rigg check's "flukt"), if it ran them.
[[nodiscard]] std::vector<WarningResult> check_warnings(const std::vector<TemplateWarning>& warnings, const json& vehicle,
                                                        const Template& t, const std::string& folder, const Files& files,
                                                        const json& flukt_report);

} // namespace rigg::detail
