// Tables of any number of inputs, and sums of terms (src/internal.hpp).

#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>

#include "internal.hpp"

#include <flukt/io/json.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace rigg::detail {

namespace {

/// The last part of a variable's name: "alpha" for "aero.alpha".
std::string short_name(const std::string& name) {
    const std::size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(dot + 1);
}

/// Whether a column's heading names a variable, in full or by its last part.
bool names(const std::string& heading, const std::string& variable) {
    const std::string h = lower(heading);
    return h == lower(variable) || h == lower(short_name(variable));
}

} // namespace

std::vector<CsvRow> csv_rows(const std::string& text) {
    std::vector<CsvRow> rows;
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
        CsvRow row;
        row.line = line_number;
        std::size_t f = 0;
        while (f <= line.size()) {
            const std::size_t comma = std::min(line.find(',', f), line.size());
            row.cells.push_back(trim(std::string_view(line).substr(f, comma - f)));
            f = comma + 1;
        }
        // Spreadsheet exports often end lines with a separator.
        while (row.cells.size() > 1 && row.cells.back().empty()) {
            row.cells.pop_back();
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

namespace {

bool all_numbers(const std::vector<std::string>& cells, std::size_t from) {
    double x = 0.0;
    for (std::size_t i = from; i < cells.size(); ++i) {
        if (!parse_number(cells[i], x)) {
            return false;
        }
    }
    return true;
}

double cell_number(const CsvRow& row, std::size_t i, const std::string& source) {
    double x = 0.0;
    if (i >= row.cells.size() || !parse_number(row.cells[i], x)) {
        throw Error(source + ":" + std::to_string(row.line) + ": \"" + (i < row.cells.size() ? row.cells[i] : "") +
                    "\" is not a number");
    }
    return x;
}

void check_increasing(const std::vector<double>& axis, const std::string& what, const std::string& source) {
    for (std::size_t i = 1; i < axis.size(); ++i) {
        if (!(axis[i] > axis[i - 1])) {
            throw Error(source + ": the points of " + what + " must increase, but " + number(axis[i]) + " comes after " +
                        number(axis[i - 1]));
        }
    }
}

/// A grid as Flukt reads one: the first row a corner cell and the second input's points, then a
/// row for each point of the first input.
TableN read_grid(const std::vector<CsvRow>& rows, const std::string& source, const std::vector<std::string>& inputs) {
    TableN t;
    t.input_columns = {"rows", "columns"};
    t.value_column = "cells";
    t.axes.resize(2);
    const CsvRow& first = rows.front();
    for (std::size_t c = 1; c < first.cells.size(); ++c) {
        t.axes[1].push_back(cell_number(first, c, source));
    }
    for (std::size_t r = 1; r < rows.size(); ++r) {
        const CsvRow& row = rows[r];
        if (row.cells.size() != first.cells.size()) {
            throw Error(source + ":" + std::to_string(row.line) + ": expected " + std::to_string(first.cells.size()) +
                        " columns like the first row, found " + std::to_string(row.cells.size()));
        }
        t.axes[0].push_back(cell_number(row, 0, source));
        for (std::size_t c = 1; c < row.cells.size(); ++c) {
            t.values.push_back(cell_number(row, c, source));
        }
    }
    if (t.axes[0].size() < 2 || t.axes[1].size() < 2) {
        throw Error(source + ": a grid needs at least two points of each input");
    }
    check_increasing(t.axes[0], inputs[0] + " (the first column)", source);
    check_increasing(t.axes[1], inputs[1] + " (the first row)", source);
    return t;
}

} // namespace

std::string inputs_problem(const json& table_inputs, const Slot& slot) {
    const auto list = [](const json& inputs) {
        std::vector<std::string> names;
        if (inputs.is_array()) {
            for (const json& i : inputs) {
                names.push_back(i.is_string() ? i.get<std::string>() : i.dump());
            }
        } else if (inputs.is_string()) {
            names.push_back(inputs.get<std::string>());
        }
        return names;
    };
    const std::vector<std::string> given = list(table_inputs);
    const std::string over = given.empty() ? "no variable" : join(given);
    if (!slot.any_inputs) {
        if (table_inputs != json(slot.inputs)) {
            return "is over " + over + ", but the slot " + slot.name + " is over " + join(slot.inputs);
        }
        return {};
    }
    if (given.empty() || !table_inputs.is_array()) {
        return "is over " + over + ", but " + (slot.terms.empty() ? "the slot " : "the terms of ") + slot.name +
               " are over some of " + join(slot.inputs, " or ");
    }
    std::set<std::string> seen;
    for (const std::string& input : given) {
        if (std::find(slot.inputs.begin(), slot.inputs.end(), input) == slot.inputs.end()) {
            return "is over " + input + ", which " + (slot.terms.empty() ? "the slot " : "the terms of ") + slot.name +
                   " cannot be over; they may be over " + join(slot.inputs, " or ");
        }
        if (!seen.insert(input).second) {
            return "is over " + input + " twice";
        }
    }
    return {};
}

std::vector<std::string> sum_terms(const std::string& expression) {
    // Split at the additions outside brackets, but not in a number's exponent ("1e+3").
    std::vector<std::string> parts;
    int depth = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= expression.size(); ++i) {
        const char c = i < expression.size() ? expression[i] : '+';
        if (c == '(') {
            ++depth;
        } else if (c == ')') {
            --depth;
        } else if (c == '+' && depth == 0) {
            const bool exponent = i >= 2 && (expression[i - 1] == 'e' || expression[i - 1] == 'E') &&
                                  expression[i - 2] >= '0' && expression[i - 2] <= '9';
            if (!exponent || i == expression.size()) {
                parts.push_back(expression.substr(start, i - start));
                start = i + 1;
            }
        }
    }
    return parts;
}

std::vector<Term> parse_sum(const std::string& expression, const Template& t) {
    std::vector<Term> terms;
    for (const std::string& part : sum_terms(expression)) {
        Term term;
        term.text = trim(part);
        double x = 0.0;
        if (term.text.empty()) {
            term.read = false;
        } else if (parse_number(term.text, x)) {
            term.number = x;
        } else if (is_name(term.text)) {
            term.name = term.text;
        } else if (const std::size_t star = term.text.find('*');
                   star != std::string::npos && term.text.find('*', star + 1) == std::string::npos) {
            const std::string left = trim(std::string_view(term.text).substr(0, star));
            const std::string right = trim(std::string_view(term.text).substr(star + 1));
            if (is_name(left) && is_name(right) && t.find_factor(left) != nullptr) {
                term.factor = left;
                term.name = right;
            } else if (is_name(left) && is_name(right) && t.find_factor(right) != nullptr) {
                term.factor = right;
                term.name = left;
            } else {
                term.read = false;
            }
        } else {
            term.read = false;
        }
        terms.push_back(std::move(term));
    }
    // "0" alone is a sum of no terms.
    if (terms.size() == 1 && terms[0].number && *terms[0].number == 0.0) {
        terms.clear();
    }
    return terms;
}

std::string term_text(const std::string& factor, const std::string& name) {
    return factor.empty() ? name : factor + " * " + name;
}

std::string sum_text(const std::vector<Term>& terms) {
    std::string out;
    for (const Term& t : terms) {
        out += (out.empty() ? "" : " + ") + t.text;
    }
    return out.empty() ? "0" : out;
}

TableN read_table(const std::string& text, const std::string& source, std::vector<std::string>& inputs,
                  const std::vector<std::string>& allowed, const std::string& input_column,
                  const std::string& value_column, const std::string& preferred) {
    const std::vector<CsvRow> rows = csv_rows(text);
    if (rows.size() < 2) {
        throw Error(source + ": a table needs at least two rows");
    }
    const CsvRow& first = rows.front();
    const bool header = !all_numbers(first.cells, 0);

    // A grid: a corner cell, then numbers. The corner cell may name the inputs, the rows' and
    // the columns', as "beta\alpha".
    if (first.cells.size() >= 3 && all_numbers(first.cells, 1) && (header || inputs.size() == 2)) {
        if (inputs.empty()) {
            const std::string& corner = first.cells[0];
            if (const std::size_t slash = corner.find('\\'); slash != std::string::npos) {
                for (const std::string& part : {corner.substr(0, slash), corner.substr(slash + 1)}) {
                    for (const std::string& a : allowed) {
                        if (names(trim(part), a) && std::find(inputs.begin(), inputs.end(), a) == inputs.end()) {
                            inputs.push_back(a);
                            break;
                        }
                    }
                }
                if (inputs.size() != 2) {
                    inputs.clear();
                }
            }
        }
        if (inputs.size() != 2) {
            throw Error(source + " is a grid of two inputs: say which they are, the rows' and the columns', with "
                                 "--inputs <first>,<second>, or name them in its corner cell, as <first>\\<second>");
        }
        return read_grid(rows, source, inputs);
    }

    // Columns. Their headings say which input each is.
    std::vector<std::string> headings;
    if (header) {
        headings = first.cells;
    } else {
        for (std::size_t i = 0; i < first.cells.size(); ++i) {
            headings.push_back("column " + std::to_string(i + 1));
        }
    }
    if (inputs.empty()) {
        for (const std::string& h : headings) {
            for (const std::string& a : allowed) {
                if (names(h, a) && std::find(inputs.begin(), inputs.end(), a) == inputs.end()) {
                    inputs.push_back(a);
                    break;
                }
            }
        }
        if (inputs.empty()) {
            throw Error(source + ": no column is named like an input it may be over (" + join(allowed, " or ") +
                        "); name the columns, or say which inputs it is over with --inputs");
        }
    }
    if (inputs.size() == 1) {
        std::string column = input_column;
        if (column.empty() && header) {
            for (const std::string& h : headings) {
                if (names(h, inputs[0])) {
                    column = h;
                }
            }
        }
        const Table1 one = read_csv_table(text, source, column, value_column, preferred);
        return TableN{{one.input_column}, one.value_column, {one.inputs}, one.values};
    }
    if (!input_column.empty()) {
        throw Error("--input-column is for a table of one input; the columns of " + source +
                    " are found by the names of its inputs");
    }
    std::vector<std::size_t> in(inputs.size(), headings.size());
    bool any_named = false;
    for (std::size_t k = 0; k < inputs.size(); ++k) {
        for (std::size_t c = 0; c < headings.size(); ++c) {
            if (header && names(headings[c], inputs[k])) {
                in[k] = c;
                any_named = true;
            }
        }
    }
    // The inputs not found by name are in the first columns, in order, if those found by name
    // are where that order puts them ("mach,alt_ft,throttle,thrust").
    bool in_order = true;
    for (std::size_t k = 0; k < inputs.size(); ++k) {
        in_order = in_order && (in[k] == headings.size() || in[k] == k);
    }
    for (std::size_t k = 0; k < inputs.size() && (in_order || !any_named); ++k) {
        in[k] = k;
    }
    for (std::size_t k = 0; k < inputs.size(); ++k) {
        if (in[k] >= headings.size()) {
            throw Error(source + ": no column is named like the input " + inputs[k] + " (or " + short_name(inputs[k]) +
                        "); the columns are " + join(headings));
        }
    }
    std::size_t out = headings.size();
    for (std::size_t c = 0; c < headings.size(); ++c) {
        const bool is_input = std::find(in.begin(), in.end(), c) != in.end();
        if (!value_column.empty() ? headings[c] == value_column
                                  : (!is_input && !preferred.empty() && lower(headings[c]) == lower(preferred))) {
            out = c;
        }
    }
    if (out == headings.size() && value_column.empty()) {
        std::vector<std::size_t> left;
        for (std::size_t c = 0; c < headings.size(); ++c) {
            if (std::find(in.begin(), in.end(), c) == in.end()) {
                left.push_back(c);
            }
        }
        if (left.size() == 1) {
            out = left[0];
        }
    }
    if (out == headings.size()) {
        throw Error(source + ": which column are the values? The columns are " + join(headings) +
                    (value_column.empty() ? "; name one with --column" : "; there is none named \"" + value_column + "\""));
    }
    if (std::find(in.begin(), in.end(), out) != in.end()) {
        throw Error(source + ": the column \"" + headings[out] + "\" is both an input and the values");
    }

    // The grid's points, and a value at each.
    TableN t;
    t.value_column = headings[out];
    t.axes.resize(inputs.size());
    std::vector<std::set<double>> points(inputs.size());
    std::map<std::vector<double>, std::pair<double, int>> cells;
    for (std::size_t r = header ? 1 : 0; r < rows.size(); ++r) {
        const CsvRow& row = rows[r];
        if (row.cells.size() != headings.size()) {
            throw Error(source + ":" + std::to_string(row.line) + ": expected " + std::to_string(headings.size()) +
                        " columns, found " + std::to_string(row.cells.size()));
        }
        std::vector<double> key;
        for (std::size_t k = 0; k < inputs.size(); ++k) {
            key.push_back(cell_number(row, in[k], source));
            points[k].insert(key.back());
        }
        const double v = cell_number(row, out, source);
        if (const auto found = cells.find(key); found != cells.end()) {
            throw Error(source + ":" + std::to_string(row.line) + ": the same point as line " +
                        std::to_string(found->second.second));
        }
        cells[key] = {v, row.line};
    }
    std::size_t size = 1;
    for (std::size_t k = 0; k < inputs.size(); ++k) {
        t.input_columns.push_back(headings[in[k]]);
        t.axes[k].assign(points[k].begin(), points[k].end());
        if (t.axes[k].size() < 2) {
            throw Error(source + ": a table needs at least two points of each input, and " + inputs[k] + " has one");
        }
        size *= t.axes[k].size();
    }
    if (cells.size() != size) {
        std::string sizes;
        for (std::size_t k = 0; k < inputs.size(); ++k) {
            sizes += (k > 0 ? " x " : "") + std::to_string(t.axes[k].size());
        }
        throw Error(source + ": a table of " + std::to_string(inputs.size()) + " inputs needs a value at every point of "
                    "its grid, " + sizes + " = " + std::to_string(size) + " rows, but it has " + std::to_string(cells.size()));
    }
    // The map's order is the grid's, with the last input varying fastest.
    for (const auto& [key, value] : cells) {
        t.values.push_back(value.first);
    }
    return t;
}

std::optional<Ranges> table_ranges(const json& def, const std::string& folder, const Files& files) {
    std::vector<std::string> inputs;
    if (def.contains("inputs") && def.at("inputs").is_array()) {
        for (const json& i : def.at("inputs")) {
            if (!i.is_string()) {
                return std::nullopt;
            }
            inputs.push_back(i.get<std::string>());
        }
    } else if (def.contains("inputs") && def.at("inputs").is_string()) {
        inputs.push_back(def.at("inputs").get<std::string>());
    }
    if (inputs.empty()) {
        return std::nullopt;
    }
    std::vector<std::vector<double>> axes;
    const json& table = def.at("table");
    try {
        json spec;
        if (table.is_string()) {
            const std::string path = join_path(folder, table.get<std::string>());
            const std::optional<std::string> text = files.read(path);
            if (!text) {
                return std::nullopt;
            }
            if (path.size() > 5 && (path.substr(path.size() - 5) == ".json" || path.substr(path.size() - 6) == ".jsonc")) {
                spec = flukt::parse_json(*text, path);
            } else {
                std::vector<std::string> given = inputs;
                const TableN t = read_table(*text, path, given, inputs, "", "", "");
                axes = t.axes;
            }
        } else {
            spec = table;
        }
        if (axes.empty()) {
            if (!spec.is_object() || !spec.contains("axes") || !spec.at("axes").is_array()) {
                return std::nullopt;
            }
            for (const json& axis : spec.at("axes")) {
                if (!axis.is_array() || axis.empty() || !axis.front().is_number() || !axis.back().is_number()) {
                    return std::nullopt;
                }
                axes.push_back({axis.front().get<double>(), axis.back().get<double>()});
            }
        }
    } catch (const std::exception&) {
        return std::nullopt;
    }
    if (axes.size() != inputs.size()) {
        return std::nullopt;
    }
    Ranges ranges;
    for (std::size_t k = 0; k < inputs.size(); ++k) {
        ranges.push_back({inputs[k], {axes[k].front(), axes[k].back()}});
    }
    return ranges;
}

} // namespace rigg::detail
