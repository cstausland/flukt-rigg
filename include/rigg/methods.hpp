#pragma once

// The methods (docs/methods.md): computing a template's slots from a description of the
// vehicle, the inputs in the vehicle file's extension flukt.rigg, such as a rocket's parts
// and its motor. rigg generate runs them and writes their tables into the design; the
// extension keeps a record of what they wrote, so that rigg check can say whether the
// tables are up to date with the inputs.

#include <rigg/templates.hpp>

#include <string>
#include <vector>

namespace rigg {

class Files;

struct GenerateOptions {
    /// The methods to run, by name; every method of the template if empty.
    std::vector<std::string> methods{};
    /// The slots to fill; every slot the methods fill if empty. A slot named here is filled
    /// even if it holds a table of the user's own.
    std::vector<std::string> slots{};
    /// Replace variables and files that rigg generate did not make, or that were changed
    /// since it made them, and fill every slot.
    bool force = false;
};

/// What rigg generate did.
struct GenerateResult {
    /// The methods it ran.
    std::vector<std::string> methods;
    /// The variables and files it wrote.
    std::vector<std::string> variables;
    std::vector<std::string> files;
    /// The slots it filled: "cna with cna_barrowman at setup.variables.cna".
    std::vector<std::string> filled;
    /// Other changes: the envelope, the parameters' values.
    std::vector<std::string> changes;
    /// The places it left as they were, since they hold something of the user's own, and how
    /// to fill them anyway.
    std::vector<std::string> left;

    [[nodiscard]] json to_json() const;
};

/// Runs the template's methods on the vehicle file's inputs and writes what they give: their
/// tables as variables (in the file, or beside it in data/ if longer than ten points), the
/// slots filled with them, and the record of what was written. Throws rigg::Error, saying
/// why, if the file has no inputs, they are incomplete for a method, or a variable or file to
/// write is the user's own (unless `force`); nothing is written then.
GenerateResult generate(const std::string& path, const Catalogue& catalogue, Files& files,
                        const GenerateOptions& options = {});

/// What the vehicle file's inputs describe, as JSON (docs/methods.md): the template's methods,
/// whether the inputs are complete for each and whether its tables are up to date, and a
/// summary of the vehicle. Throws rigg::Error if the file is not made from a template.
[[nodiscard]] json describe_inputs(const std::string& path, const Catalogue& catalogue, const Files& files);

/// Writes the template's example inputs into the vehicle file's extension, and the files they
/// name (a motor file) beside it. Returns the paths written. Throws rigg::Error if the file has
/// inputs already, or one of the files is there with other content, unless `overwrite`.
std::vector<std::string> write_example_inputs(const std::string& path, const Catalogue& catalogue, Files& files,
                                              bool overwrite = false);

} // namespace rigg
