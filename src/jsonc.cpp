// Editing JSONC in place (include/rigg/jsonc.hpp). The parser keeps where every value is in
// the text; an edit is a list of text replacements, after which the text is parsed again and
// its value compared with the value the edit meant to give.

#include <rigg/error.hpp>
#include <rigg/jsonc.hpp>

#include <algorithm>
#include <cstdint>

namespace rigg::jsonc {

using detail::Node;

namespace {

constexpr std::size_t npos = std::string::npos;

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
bool is_blank(char c) { return c == ' ' || c == '\t'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }

std::pair<int, int> line_and_column(const std::string& text, std::size_t pos) {
    int line = 1;
    std::size_t start = 0;
    for (std::size_t i = 0; i < pos && i < text.size(); ++i) {
        if (text[i] == '\n') {
            ++line;
            start = i + 1;
        }
    }
    return {line, static_cast<int>(pos - start) + 1};
}

void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

/// Reads JSONC text into a JSON value and the nodes that say where each value is.
class Parser {
public:
    Parser(const std::string& text, const std::string& source, std::vector<Node>& nodes)
        : text_(text), source_(source), nodes_(nodes) {}

    json parse_document() {
        if (text_.compare(0, 3, "\xEF\xBB\xBF") == 0) {
            pos_ = 3;
        }
        skip();
        if (pos_ >= text_.size()) {
            fail("expected a JSON value; the file is empty");
        }
        json value;
        parse_value(value, npos, {});
        skip();
        if (pos_ < text_.size()) {
            fail("unexpected text after the end of the value");
        }
        return value;
    }

private:
    [[noreturn]] void fail_at(std::size_t pos, const std::string& message) const {
        const auto [line, column] = line_and_column(text_, pos);
        throw Error(source_ + ":" + std::to_string(line) + ":" + std::to_string(column) + ": " + message);
    }
    [[noreturn]] void fail(const std::string& message) const { fail_at(pos_, message); }

    char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }

    void skip() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (is_space(c)) {
                ++pos_;
            } else if (c == '/' && pos_ + 1 < text_.size() && text_[pos_ + 1] == '/') {
                pos_ = text_.find('\n', pos_);
                if (pos_ == npos) {
                    pos_ = text_.size();
                }
            } else if (c == '/' && pos_ + 1 < text_.size() && text_[pos_ + 1] == '*') {
                const std::size_t end = text_.find("*/", pos_ + 2);
                if (end == npos) {
                    fail("a comment /* without its closing */");
                }
                pos_ = end + 2;
            } else {
                return;
            }
        }
    }

    std::size_t parse_value(json& out, std::size_t member_begin, std::string key) {
        const std::size_t index = nodes_.size();
        nodes_.emplace_back();
        nodes_[index].begin = pos_;
        nodes_[index].member_begin = member_begin == npos ? pos_ : member_begin;
        nodes_[index].key = std::move(key);
        const char c = peek();
        if (c == '{') {
            nodes_[index].kind = Node::Kind::object;
            parse_object(out, index);
        } else if (c == '[') {
            nodes_[index].kind = Node::Kind::array;
            parse_array(out, index);
        } else if (c == '"') {
            nodes_[index].kind = Node::Kind::string;
            out = parse_string();
        } else if (c == '-' || is_digit(c)) {
            nodes_[index].kind = Node::Kind::number;
            parse_number(out);
        } else if (literal("true")) {
            out = true;
        } else if (literal("false")) {
            out = false;
        } else if (literal("null")) {
            out = nullptr;
        } else {
            fail("expected a value: an object, an array, a string, a number, true, false or null");
        }
        nodes_[index].end = pos_;
        return index;
    }

    bool literal(std::string_view word) {
        if (text_.compare(pos_, word.size(), word) != 0) {
            return false;
        }
        const std::size_t after = pos_ + word.size();
        if (after < text_.size()) {
            const char c = text_[after];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '_') {
                return false;
            }
        }
        pos_ = after;
        return true;
    }

    void parse_object(json& out, std::size_t index) {
        ++pos_;
        out = json::object();
        skip();
        if (peek() == '}') {
            ++pos_;
            return;
        }
        while (true) {
            skip();
            if (peek() != '"') {
                fail(peek() == '}' ? "a comma after the last member: remove it"
                                   : "expected a key in double quotes");
            }
            const std::size_t key_begin = pos_;
            std::string key = parse_string();
            if (out.contains(key)) {
                fail_at(key_begin, "the key \"" + key + "\" is given twice in this object");
            }
            skip();
            if (peek() != ':') {
                fail("expected ':' after the key");
            }
            ++pos_;
            skip();
            json child;
            const std::size_t child_index = parse_value(child, key_begin, key);
            nodes_[index].children.push_back(child_index);
            out[key] = std::move(child);
            skip();
            if (peek() == ',') {
                ++pos_;
            } else if (peek() == '}') {
                ++pos_;
                return;
            } else {
                fail("expected ',' or '}' after the member");
            }
        }
    }

    void parse_array(json& out, std::size_t index) {
        ++pos_;
        out = json::array();
        skip();
        if (peek() == ']') {
            ++pos_;
            return;
        }
        while (true) {
            skip();
            if (peek() == ']') {
                fail("a comma after the last element: remove it");
            }
            json child;
            const std::size_t child_index = parse_value(child, npos, {});
            nodes_[index].children.push_back(child_index);
            out.push_back(std::move(child));
            skip();
            if (peek() == ',') {
                ++pos_;
            } else if (peek() == ']') {
                ++pos_;
                return;
            } else {
                fail("expected ',' or ']' after the element");
            }
        }
    }

    std::uint32_t hex4() {
        if (pos_ + 4 > text_.size()) {
            fail("expected four hexadecimal digits after \\u");
        }
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[pos_++];
            value <<= 4;
            if (is_digit(c)) {
                value |= static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                value |= static_cast<std::uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                value |= static_cast<std::uint32_t>(c - 'A' + 10);
            } else {
                fail_at(pos_ - 1, "expected four hexadecimal digits after \\u");
            }
        }
        return value;
    }

    /// Checks one character in UTF-8 that starts at pos_ with a byte of 0x80 or more, and
    /// copies it.
    void copy_utf8(std::string& out) {
        const auto lead = static_cast<unsigned char>(text_[pos_]);
        int length = 0;
        std::uint32_t min = 0;
        if (lead >= 0xC2 && lead <= 0xDF) {
            length = 2;
            min = 0x80;
        } else if (lead >= 0xE0 && lead <= 0xEF) {
            length = 3;
            min = 0x800;
        } else if (lead >= 0xF0 && lead <= 0xF4) {
            length = 4;
            min = 0x10000;
        } else {
            fail("text that is not UTF-8");
        }
        if (pos_ + static_cast<std::size_t>(length) > text_.size()) {
            fail("text that is not UTF-8");
        }
        std::uint32_t cp = lead & (0x7F >> length);
        for (int i = 1; i < length; ++i) {
            const auto c = static_cast<unsigned char>(text_[pos_ + static_cast<std::size_t>(i)]);
            if ((c & 0xC0) != 0x80) {
                fail("text that is not UTF-8");
            }
            cp = (cp << 6) | (c & 0x3F);
        }
        if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            fail("text that is not UTF-8");
        }
        out.append(text_, pos_, static_cast<std::size_t>(length));
        pos_ += static_cast<std::size_t>(length);
    }

    std::string parse_string() {
        const std::size_t start = pos_;
        ++pos_;
        std::string out;
        while (true) {
            if (pos_ >= text_.size()) {
                fail_at(start, "a string without its closing quote");
            }
            const auto c = static_cast<unsigned char>(text_[pos_]);
            if (c == '"') {
                ++pos_;
                return out;
            }
            if (c < 0x20) {
                fail(c == '\n' ? "a string without its closing quote on its line"
                               : "a control character in a string: write it as an escape, such as \\t");
            }
            if (c >= 0x80) {
                copy_utf8(out);
                continue;
            }
            if (c != '\\') {
                out += static_cast<char>(c);
                ++pos_;
                continue;
            }
            ++pos_;
            const char e = peek();
            ++pos_;
            switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                std::uint32_t cp = hex4();
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (text_.compare(pos_, 2, "\\u") != 0) {
                        fail("a \\u escape of the first half of a surrogate pair without its second half");
                    }
                    pos_ += 2;
                    const std::uint32_t low = hex4();
                    if (low < 0xDC00 || low > 0xDFFF) {
                        fail("a \\u escape of the first half of a surrogate pair without its second half");
                    }
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    fail("a \\u escape of the second half of a surrogate pair without its first half");
                }
                append_utf8(out, cp);
                break;
            }
            default:
                fail_at(pos_ - 2, "an unknown escape in a string");
            }
        }
    }

    void parse_number(json& out) {
        const std::size_t start = pos_;
        if (peek() == '-') {
            ++pos_;
        }
        if (peek() == '0') {
            ++pos_;
        } else if (is_digit(peek())) {
            while (is_digit(peek())) {
                ++pos_;
            }
        } else {
            fail("expected a digit");
        }
        if (peek() == '.') {
            ++pos_;
            if (!is_digit(peek())) {
                fail("expected a digit after the decimal point");
            }
            while (is_digit(peek())) {
                ++pos_;
            }
        }
        if (peek() == 'e' || peek() == 'E') {
            ++pos_;
            if (peek() == '+' || peek() == '-') {
                ++pos_;
            }
            if (!is_digit(peek())) {
                fail("expected a digit in the exponent");
            }
            while (is_digit(peek())) {
                ++pos_;
            }
        }
        try {
            out = json::parse(text_.substr(start, pos_ - start));
        } catch (const json::exception&) {
            fail_at(start, "a number out of range");
        }
    }

    const std::string& text_;
    const std::string& source_;
    std::vector<Node>& nodes_;
    std::size_t pos_ = 0;
};

std::string dump_scalar(const ordered_json& value) {
    return value.dump(-1, ' ', false, json::error_handler_t::strict);
}

/// The value on one line: { "a": 1, "b": [1, 2] }.
std::string inline_text(const ordered_json& value) {
    if (value.is_object()) {
        if (value.empty()) {
            return "{}";
        }
        std::string out = "{ ";
        bool first = true;
        for (const auto& [key, item] : value.items()) {
            if (!first) {
                out += ", ";
            }
            first = false;
            out += dump_scalar(ordered_json(key)) + ": " + inline_text(item);
        }
        return out + " }";
    }
    if (value.is_array()) {
        std::string out = "[";
        bool first = true;
        for (const ordered_json& item : value) {
            if (!first) {
                out += ", ";
            }
            first = false;
            out += inline_text(item);
        }
        return out + "]";
    }
    return dump_scalar(value);
}

std::optional<std::size_t> parse_index(const std::string& token) {
    if (token.empty() || (token.size() > 1 && token[0] == '0') ||
        !std::all_of(token.begin(), token.end(), is_digit) || token.size() > 9) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::stoul(token));
}

/// Sets a value in a plain JSON value as Document::set does in the text.
void set_in(json& root, const std::vector<std::string>& tokens, const json& value) {
    if (tokens.empty()) {
        root = value;
        return;
    }
    json* current = &root;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const bool last = i + 1 == tokens.size();
        const std::string& token = tokens[i];
        if (current->is_array()) {
            const auto index = parse_index(token);
            if (token == "-" || (index && *index == current->size())) {
                current->push_back(last ? value : json::object());
                current = &current->back();
            } else {
                current = &current->at(index.value());
                if (last) {
                    *current = value;
                }
            }
        } else {
            if (current->is_null()) {
                *current = json::object();
            }
            if (last) {
                (*current)[token] = value;
            } else {
                if (!current->contains(token)) {
                    (*current)[token] = json::object();
                }
                current = &(*current)[token];
            }
        }
    }
}

} // namespace

std::vector<std::string> split_pointer(std::string_view pointer) {
    std::vector<std::string> tokens;
    if (pointer.empty()) {
        return tokens;
    }
    if (pointer[0] != '/') {
        throw Error("a JSON pointer must start with '/': \"" + std::string(pointer) + "\"");
    }
    std::string token;
    for (std::size_t i = 1; i <= pointer.size(); ++i) {
        if (i == pointer.size() || pointer[i] == '/') {
            tokens.push_back(token);
            token.clear();
        } else if (pointer[i] == '~') {
            const char next = i + 1 < pointer.size() ? pointer[i + 1] : '\0';
            if (next == '0') {
                token += '~';
            } else if (next == '1') {
                token += '/';
            } else {
                throw Error("a JSON pointer with '~' not followed by 0 or 1: \"" + std::string(pointer) + "\"");
            }
            ++i;
        } else {
            token += pointer[i];
        }
    }
    return tokens;
}

std::string escape_token(std::string_view token) {
    std::string out;
    for (const char c : token) {
        if (c == '~') {
            out += "~0";
        } else if (c == '/') {
            out += "~1";
        } else {
            out += c;
        }
    }
    return out;
}

std::string make_pointer(const std::vector<std::string>& tokens) {
    std::string out;
    for (const std::string& token : tokens) {
        out += '/';
        out += escape_token(token);
    }
    return out;
}

std::string describe_pointer(std::string_view pointer) {
    std::string out;
    for (const std::string& token : split_pointer(pointer)) {
        if (!out.empty() && parse_index(token)) {
            out += "[" + token + "]";
        } else {
            if (!out.empty()) {
                out += '.';
            }
            out += token;
        }
    }
    return out;
}

const json* lookup(const json& value, std::string_view pointer) {
    const json* current = &value;
    for (const std::string& token : split_pointer(pointer)) {
        if (current->is_object()) {
            const auto it = current->find(token);
            if (it == current->end()) {
                return nullptr;
            }
            current = &*it;
        } else if (current->is_array()) {
            const auto index = parse_index(token);
            if (!index || *index >= current->size()) {
                return nullptr;
            }
            current = &(*current)[*index];
        } else {
            return nullptr;
        }
    }
    return current;
}

Document::Document(std::string text, std::string source)
    : text_(std::move(text)), source_(std::move(source)) {
    parse();
}

void Document::parse() {
    std::vector<Node> nodes;
    Parser parser(text_, source_, nodes);
    value_ = parser.parse_document();
    nodes_ = std::move(nodes);

    style_.newline = text_.find("\r\n") != npos ? "\r\n" : "\n";
    // The indentation: the first step in from a container to a member on a line of its own.
    for (const Node& node : nodes_) {
        bool found = false;
        for (const std::size_t child : node.children) {
            const Node& c = nodes_[child];
            if (!first_on_line(c.member_begin) || line_start(c.member_begin) == line_start(node.member_begin)) {
                continue;
            }
            const std::string outer = line_indent(node.member_begin);
            const std::string inner = line_indent(c.member_begin);
            if (inner.size() > outer.size() && inner.compare(0, outer.size(), outer) == 0) {
                style_.indent = inner.substr(outer.size());
                found = true;
                break;
            }
        }
        if (found) {
            break;
        }
    }
}

std::optional<std::size_t> Document::find(const std::vector<std::string>& tokens) const {
    std::size_t current = 0;
    for (const std::string& token : tokens) {
        const Node& node = nodes_[current];
        std::optional<std::size_t> next;
        if (node.kind == Node::Kind::object) {
            for (const std::size_t child : node.children) {
                if (nodes_[child].key == token) {
                    next = child;
                    break;
                }
            }
        } else if (node.kind == Node::Kind::array) {
            const auto index = parse_index(token);
            if (index && *index < node.children.size()) {
                next = node.children[*index];
            }
        }
        if (!next) {
            return std::nullopt;
        }
        current = *next;
    }
    return current;
}

bool Document::contains(std::string_view pointer) const {
    return find(split_pointer(pointer)).has_value();
}

std::optional<json> Document::get(std::string_view pointer) const {
    const json* found = lookup(value_, pointer);
    if (found == nullptr) {
        return std::nullopt;
    }
    return *found;
}

std::vector<std::string> Document::keys(std::string_view pointer) const {
    std::vector<std::string> out;
    const auto index = find(split_pointer(pointer));
    if (index && nodes_[*index].kind == Node::Kind::object) {
        for (const std::size_t child : nodes_[*index].children) {
            out.push_back(nodes_[child].key);
        }
    }
    return out;
}

std::optional<std::pair<int, int>> Document::position(std::string_view pointer) const {
    const auto index = find(split_pointer(pointer));
    if (!index) {
        return std::nullopt;
    }
    return line_and_column(text_, nodes_[*index].begin);
}

std::size_t Document::line_start(std::size_t pos) const {
    if (pos == 0) {
        return 0;
    }
    const std::size_t newline = text_.rfind('\n', pos - 1);
    return newline == npos ? 0 : newline + 1;
}

std::string Document::line_indent(std::size_t pos) const {
    const std::size_t start = line_start(pos);
    std::size_t end = start;
    while (end < text_.size() && is_blank(text_[end])) {
        ++end;
    }
    return text_.substr(start, end - start);
}

bool Document::first_on_line(std::size_t pos) const {
    for (std::size_t i = line_start(pos); i < pos; ++i) {
        if (!is_blank(text_[i])) {
            return false;
        }
    }
    return true;
}

std::size_t Document::comma_after(std::size_t pos) const {
    while (pos < text_.size()) {
        const char c = text_[pos];
        if (c == ',') {
            return pos;
        }
        if (text_.compare(pos, 2, "//") == 0) {
            pos = text_.find('\n', pos);
            if (pos == npos) {
                break;
            }
        } else if (text_.compare(pos, 2, "/*") == 0) {
            pos = text_.find("*/", pos + 2);
            if (pos == npos) {
                break;
            }
            pos += 2;
        } else if (is_space(c)) {
            ++pos;
        } else {
            break;
        }
    }
    throw Error(source_ + ": internal error: no comma where one was expected");
}

std::optional<std::size_t> Document::rest_of_line(std::size_t pos) const {
    while (pos < text_.size()) {
        const char c = text_[pos];
        if (c == '\n' || c == '\r') {
            return pos;
        }
        if (is_blank(c)) {
            ++pos;
        } else if (text_.compare(pos, 2, "//") == 0) {
            const std::size_t newline = text_.find('\n', pos);
            if (newline == npos) {
                return text_.size();
            }
            return newline > pos && text_[newline - 1] == '\r' ? newline - 1 : newline;
        } else if (text_.compare(pos, 2, "/*") == 0) {
            const std::size_t end = text_.find("*/", pos + 2);
            if (end == npos || text_.find('\n', pos) < end) {
                return std::nullopt;
            }
            pos = end + 2;
        } else {
            return std::nullopt;
        }
    }
    return text_.size();
}

std::size_t Document::line_break_end(std::size_t pos) const {
    if (text_.compare(pos, 2, "\r\n") == 0) {
        return pos + 2;
    }
    if (pos < text_.size() && text_[pos] == '\n') {
        return pos + 1;
    }
    return pos;
}

std::string Document::format(const ordered_json& value, const std::string& indent, std::size_t column) const {
    const std::string one_line = inline_text(value);
    if (!value.is_structured() || value.empty() || column + one_line.size() <= style_.width) {
        return one_line;
    }
    const std::string& nl = style_.newline;
    const std::string inner = indent + style_.indent;
    std::string out;
    if (value.is_object()) {
        out = "{" + nl;
        std::size_t i = 0;
        for (const auto& [key, item] : value.items()) {
            const std::string prefix = dump_scalar(ordered_json(key)) + ": ";
            out += inner + prefix + format(item, inner, inner.size() + prefix.size());
            if (++i < value.size()) {
                out += ',';
            }
            out += nl;
        }
        return out + indent + "}";
    }
    out = "[" + nl;
    const bool scalars = std::none_of(value.begin(), value.end(), [](const ordered_json& v) { return v.is_structured(); });
    if (scalars) {
        // As many on a line as fit, as tables are usually written.
        std::string line = inner;
        for (std::size_t i = 0; i < value.size(); ++i) {
            const std::string item = dump_scalar(value[i]) + (i + 1 < value.size() ? "," : "");
            if (line.size() > inner.size() && line.size() + 1 + item.size() > style_.width) {
                out += line + nl;
                line = inner;
            }
            if (line.size() > inner.size()) {
                line += ' ';
            }
            line += item;
        }
        out += line + nl;
    } else {
        for (std::size_t i = 0; i < value.size(); ++i) {
            out += inner + format(value[i], inner, inner.size()) + (i + 1 < value.size() ? "," : "") + nl;
        }
    }
    return out + indent + "]";
}

void Document::apply(std::vector<Edit> edits, const json& expected, std::string_view what) {
    // From the end of the text backwards, so that each edit leaves the offsets before it alone.
    // Insertions at the same offset end up in the order they are given: the last goes in first.
    std::vector<std::size_t> order(edits.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return edits[a].offset != edits[b].offset ? edits[a].offset > edits[b].offset : a > b;
    });
    std::string text = text_;
    std::size_t limit = npos;
    for (const std::size_t i : order) {
        const Edit& edit = edits[i];
        if (edit.offset + edit.length > limit) {
            throw Error(source_ + ": internal error: overlapping edits for " + std::string(what));
        }
        text.replace(edit.offset, edit.length, edit.text);
        limit = edit.offset;
    }
    try {
        Document edited(std::move(text), source_);
        if (edited.value_ != expected) {
            throw Error("the edited file has another value than intended");
        }
        *this = std::move(edited);
    } catch (const Error& e) {
        throw Error(source_ + ": internal error while editing " + std::string(what) + ": " + e.what());
    }
}

std::string Document::comment_lines(const std::string& comment, const std::string& indent) const {
    std::string out;
    std::size_t start = 0;
    while (start <= comment.size() && !comment.empty()) {
        const std::size_t end = std::min(comment.find('\n', start), comment.size());
        const std::string line = comment.substr(start, end - start);
        out += (line.empty() ? std::string("//") : "// " + line) + style_.newline + indent;
        start = end + 1;
    }
    return out;
}

void Document::insert_child(std::size_t parent, std::size_t at, const std::string& key, const ordered_json& value,
                            const json& expected, const std::string& comment) {
    const Node p = nodes_[parent];
    const bool object = p.kind == Node::Kind::object;
    const std::string prefix = object ? dump_scalar(ordered_json(key)) + ": " : "";
    const std::string& nl = style_.newline;
    const std::string indent = line_indent(p.member_begin);
    const std::size_t n = p.children.size();
    const std::string what = object ? "the member \"" + key + "\"" : "an element";
    std::vector<Edit> edits;

    if (n == 0) {
        const std::size_t close = p.end - 1;
        const bool blank = std::all_of(text_.begin() + static_cast<std::ptrdiff_t>(p.begin + 1),
                                       text_.begin() + static_cast<std::ptrdiff_t>(close), is_space);
        const std::string inner = indent + style_.indent;
        const std::string child =
            comment_lines(comment, inner) + prefix + format(value, inner, inner.size() + prefix.size());
        if (blank) {
            const std::string one_line = object ? "{ " + prefix + inline_text(value) + " }"
                                                : "[" + inline_text(value) + "]";
            const std::size_t column = p.begin - line_start(p.begin);
            const std::string replacement =
                comment.empty() && column + one_line.size() <= style_.width
                    ? one_line
                    : std::string(object ? "{" : "[") + nl + inner + child + nl + indent + (object ? "}" : "]");
            edits.push_back({p.begin, p.end - p.begin, replacement});
        } else if (first_on_line(close)) {
            // Only comments inside: the new child goes on a line of its own before the bracket.
            edits.push_back({line_start(close), 0, inner + child + nl});
        } else {
            edits.push_back({close, 0, nl + inner + child + nl + indent});
        }
    } else {
        const bool multi = line_start(nodes_[p.children.front()].member_begin) != line_start(p.begin);
        if (at == n) {
            const Node& last = nodes_[p.children.back()];
            if (multi) {
                const std::string own = line_indent(last.member_begin);
                const std::string child =
                    own + comment_lines(comment, own) + prefix + format(value, own, own.size() + prefix.size());
                const auto eol = rest_of_line(last.end);
                if (eol) {
                    edits.push_back({last.end, 0, ","});
                    edits.push_back({*eol, 0, nl + child});
                } else {
                    edits.push_back({last.end, 0, "," + nl + child});
                }
            } else {
                const std::size_t column = last.end - line_start(last.end) + 2 + prefix.size();
                edits.push_back({last.end, 0, ", " + prefix + format(value, indent, column)});
            }
        } else {
            const Node& next = nodes_[p.children[at]];
            if (multi && first_on_line(next.member_begin)) {
                // Comments on the lines just above the element stay with it.
                const std::size_t floor = at > 0 ? nodes_[p.children[at - 1]].end : p.begin;
                std::size_t where = line_start(next.member_begin);
                while (where > 0) {
                    const std::size_t previous = line_start(where - 1);
                    if (previous <= floor) {
                        break;
                    }
                    std::size_t first = previous;
                    while (first < where && is_blank(text_[first])) {
                        ++first;
                    }
                    if (text_.compare(first, 2, "//") != 0) {
                        break;
                    }
                    where = previous;
                }
                const std::string own = line_indent(next.member_begin);
                edits.push_back({where, 0,
                                 own + comment_lines(comment, own) + prefix +
                                     format(value, own, own.size() + prefix.size()) + "," + nl});
            } else {
                const std::size_t column = next.member_begin - line_start(next.member_begin) + prefix.size();
                edits.push_back({next.member_begin, 0, prefix + format(value, indent, column) + ", "});
            }
        }
    }
    apply(std::move(edits), expected, what);
}

void Document::set(std::string_view pointer, const json& value) {
    set(pointer, value, {});
}

void Document::set(std::string_view pointer, const json& value, const std::string& comment) {
    set_ordered(pointer, ordered_json(value), comment);
}

void Document::set_ordered(std::string_view pointer, const ordered_json& value, const std::string& comment) {
    const std::vector<std::string> tokens = split_pointer(pointer);
    const json plain(value);
    if (const json* current = lookup(value_, pointer); current != nullptr && *current == plain) {
        return;
    }
    json expected = value_;
    std::size_t node = 0;
    std::size_t depth = 0;
    for (; depth < tokens.size(); ++depth) {
        const auto next = find({tokens.begin(), tokens.begin() + static_cast<std::ptrdiff_t>(depth + 1)});
        if (!next) {
            break;
        }
        node = *next;
    }
    const std::string place = tokens.empty() ? "the whole document" : describe_pointer(pointer);
    if (depth == tokens.size()) {
        set_in(expected, tokens, plain);
        const Node& n = nodes_[node];
        const std::string indent = line_indent(n.member_begin);
        apply({{n.begin, n.end - n.begin, format(value, indent, n.begin - line_start(n.begin))}}, expected, place);
        return;
    }
    const Node& parent = nodes_[node];
    ordered_json added = value;
    for (std::size_t i = tokens.size() - 1; i > depth; --i) {
        if (tokens[i] == "-" || parse_index(tokens[i])) {
            throw Error(source_ + ": cannot set " + place + ": Rigg makes only objects on the way to a value, not arrays");
        }
        ordered_json wrapper = ordered_json::object();
        wrapper[tokens[i]] = std::move(added);
        added = std::move(wrapper);
    }
    if (parent.kind == Node::Kind::object) {
        set_in(expected, tokens, plain);
        insert_child(node, parent.children.size(), tokens[depth], added, expected, comment);
    } else if (parent.kind == Node::Kind::array) {
        const auto index = parse_index(tokens[depth]);
        if (tokens[depth] != "-" && !(index && *index == parent.children.size())) {
            throw Error(source_ + ": cannot set " + place + ": the array has " +
                        std::to_string(parent.children.size()) + " elements");
        }
        set_in(expected, tokens, plain);
        insert_child(node, parent.children.size(), {}, added, expected);
    } else {
        throw Error(source_ + ": cannot set " + place + ": " +
                    describe_pointer(make_pointer({tokens.begin(), tokens.begin() + static_cast<std::ptrdiff_t>(depth)})) +
                    " is not an object");
    }
}

void Document::insert(std::string_view pointer, const json& value) {
    insert_ordered(pointer, ordered_json(value));
}

void Document::insert_ordered(std::string_view pointer, const ordered_json& value, const std::string& comment) {
    std::vector<std::string> tokens = split_pointer(pointer);
    if (tokens.empty()) {
        throw Error(source_ + ": cannot insert the whole document");
    }
    const std::string last = tokens.back();
    tokens.pop_back();
    const auto parent = find(tokens);
    if (!parent || nodes_[*parent].kind != Node::Kind::array) {
        throw Error(source_ + ": cannot insert at " + describe_pointer(pointer) + ": there is no array there");
    }
    const std::size_t n = nodes_[*parent].children.size();
    const auto index = last == "-" ? std::optional<std::size_t>(n) : parse_index(last);
    if (!index || *index > n) {
        throw Error(source_ + ": cannot insert at " + describe_pointer(pointer) + ": the array has " +
                    std::to_string(n) + " elements");
    }
    json expected = value_;
    json* array = &expected;
    for (const std::string& token : tokens) {
        array = array->is_array() ? &(*array)[*parse_index(token)] : &(*array)[token];
    }
    array->insert(array->begin() + static_cast<std::ptrdiff_t>(*index), json(value));
    insert_child(*parent, *index, {}, value, expected, comment);
}

void Document::remove(std::string_view pointer) {
    remove(pointer, {});
}

void Document::remove(std::string_view pointer, const std::vector<std::string>& comments) {
    std::vector<std::string> tokens = split_pointer(pointer);
    if (tokens.empty()) {
        throw Error(source_ + ": cannot remove the whole document");
    }
    const auto found = find(tokens);
    if (!found) {
        throw Error(source_ + ": there is nothing at " + describe_pointer(pointer) + " to remove");
    }
    const std::string place = describe_pointer(pointer);
    const std::string last_token = tokens.back();
    tokens.pop_back();
    const std::size_t parent = *find(tokens);
    const Node p = nodes_[parent];
    const Node node = nodes_[*found];
    const std::size_t n = p.children.size();
    const std::size_t k = static_cast<std::size_t>(
        std::find(p.children.begin(), p.children.end(), *found) - p.children.begin());

    json expected = value_;
    json* container = &expected;
    for (const std::string& token : tokens) {
        container = container->is_array() ? &(*container)[*parse_index(token)] : &(*container)[token];
    }
    if (container->is_array()) {
        container->erase(k);
    } else {
        container->erase(last_token);
    }

    // Where the member's text starts: on the line of a comment just above it that reads as one
    // of `comments`, written by set.
    std::size_t first_line = line_start(node.member_begin);
    std::size_t text_begin = node.member_begin;
    if (first_on_line(node.member_begin)) {
        const std::size_t floor = k > 0 ? nodes_[p.children[k - 1]].end : p.begin;
        const std::string own = line_indent(node.member_begin);
        for (const std::string& comment : comments) {
            const std::string lines = own + comment_lines(comment, own);
            const std::string written = lines.substr(0, lines.size() - own.size());
            if (!comment.empty() && written.size() <= first_line && first_line - written.size() > floor &&
                text_.compare(first_line - written.size(), written.size(), written) == 0) {
                first_line -= written.size();
                text_begin = first_line;
                break;
            }
        }
    }

    std::vector<Edit> edits;
    const bool has_next = k + 1 < n;
    const std::size_t tail = has_next ? comma_after(node.end) + 1 : node.end;
    if (n == 1) {
        const auto eol = rest_of_line(node.end);
        const std::size_t after = eol ? *eol : node.end;
        const bool before_blank =
            std::all_of(text_.begin() + static_cast<std::ptrdiff_t>(p.begin + 1),
                        text_.begin() + static_cast<std::ptrdiff_t>(text_begin), is_space);
        const bool after_blank = std::all_of(text_.begin() + static_cast<std::ptrdiff_t>(after),
                                             text_.begin() + static_cast<std::ptrdiff_t>(p.end - 1), is_space);
        if (before_blank && after_blank) {
            edits.push_back({p.begin, p.end - p.begin, p.kind == Node::Kind::object ? "{}" : "[]"});
            apply(std::move(edits), expected, place);
            return;
        }
    }
    const bool multi = line_start(nodes_[p.children.front()].member_begin) != line_start(p.begin);
    if ((multi || n == 1) && first_on_line(node.member_begin)) {
        std::size_t start = first_line;
        std::size_t end = 0;
        if (const auto eol = rest_of_line(tail)) {
            end = line_break_end(*eol);
        } else {
            start = node.member_begin;
            end = tail;
            while (end < text_.size() && is_blank(text_[end])) {
                ++end;
            }
        }
        edits.push_back({start, end - start, ""});
        if (!has_next && k > 0) {
            edits.push_back({comma_after(nodes_[p.children[k - 1]].end), 1, ""});
        }
    } else if (has_next) {
        edits.push_back({node.member_begin, nodes_[p.children[k + 1]].member_begin - node.member_begin, ""});
    } else if (k > 0) {
        const std::size_t comma = comma_after(nodes_[p.children[k - 1]].end);
        edits.push_back({comma, node.end - comma, ""});
    } else {
        edits.push_back({node.member_begin, node.end - node.member_begin, ""});
    }
    apply(std::move(edits), expected, place);
}

} // namespace rigg::jsonc
