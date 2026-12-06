#pragma once

// Editing JSON with comments (JSONC) in place. Flukt's configurations are JSONC, and people
// edit them by hand. A tool that read a file and wrote it out again would lose the comments,
// the order of the keys and the layout, so Rigg edits the text instead: each change replaces
// only the text of the value it changes, and everything else stays exactly as it was
// (docs/user_guide.md, "How Rigg edits files").

#include <flukt/io/json.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rigg::jsonc {

using json = flukt::json;
/// A JSON value that keeps the order of its keys, for text Rigg writes.
using ordered_json = nlohmann::ordered_json;

namespace detail {

/// A value in the text: where it is, and for objects and arrays, what it holds.
struct Node {
    enum class Kind { object, array, string, number, literal };
    Kind kind = Kind::literal;
    std::size_t begin = 0;         ///< The first character of the value.
    std::size_t end = 0;           ///< One past its last character.
    std::size_t member_begin = 0;  ///< Where its member starts: the key's quote, or the value.
    std::string key;               ///< The key, for members of an object.
    std::vector<std::size_t> children;
};

} // namespace detail

/// A JSONC document, kept as its text.
///
/// The text may have comments (`//` and `/* */`) and a byte order mark, and its lines may end
/// in "\n" or "\r\n"; edits keep all of these. As in Flukt, a comma after the last member is
/// an error. A key given twice in one object is an error too, since an edit could not know
/// which of them is meant.
///
/// Places in the document are JSON pointers (RFC 6901): "/setup/models/drag/cd",
/// "/phases/0/until", "" for the whole document.
class Document {
public:
    /// Parses `text`. Throws rigg::Error naming `source`, the line and the column if it is not
    /// valid JSONC.
    explicit Document(std::string text, std::string source = "text");

    [[nodiscard]] const std::string& text() const noexcept { return text_; }
    [[nodiscard]] const std::string& source() const noexcept { return source_; }

    /// The value, without comments.
    [[nodiscard]] const json& value() const noexcept { return value_; }

    [[nodiscard]] bool contains(std::string_view pointer) const;

    /// The value at `pointer`, or nothing if there is none.
    [[nodiscard]] std::optional<json> get(std::string_view pointer) const;

    /// The keys of the object at `pointer` in the order the text has them (the value sorts
    /// them). Empty if there is no object there.
    [[nodiscard]] std::vector<std::string> keys(std::string_view pointer) const;

    /// The line and column (from 1) where the value at `pointer` starts, for messages.
    [[nodiscard]] std::optional<std::pair<int, int>> position(std::string_view pointer) const;

    /// Sets the value at `pointer`. A missing member is added at the end of its object, with
    /// any objects on the way to it; "-" as the last token appends to an array. Nothing
    /// changes if the value is already there. New text follows the file's indentation and
    /// line endings, and fits on one line where it is short enough.
    void set(std::string_view pointer, const json& value);

    /// The same, and a member it adds gets `comment` on the lines above it, as "// " lines
    /// (one per line of the comment). A value that replaces another keeps the comments there
    /// are; a member added to an object written on one line gets no comment.
    void set(std::string_view pointer, const json& value, const std::string& comment);

    /// The same with a value whose objects keep the order of their keys, so that new text
    /// has them in that order rather than sorted.
    void set_ordered(std::string_view pointer, const ordered_json& value, const std::string& comment = {});

    /// Inserts `value` into an array before the element `pointer` names, or at the end for
    /// "-". Comments on the lines just above that element stay with it.
    void insert(std::string_view pointer, const json& value);

    /// The same with a value whose objects keep the order of their keys, and `comment` on the
    /// lines above it, as set writes one, where the array has one element to a line.
    void insert_ordered(std::string_view pointer, const ordered_json& value, const std::string& comment = {});

    /// Removes the member or array element at `pointer`. A comment after it on its last line
    /// goes with it; comments on the lines above it stay. Throws rigg::Error if there is none.
    void remove(std::string_view pointer);

    /// The same, and a comment on the lines just above it goes with it too if it reads as one
    /// of `comments` would be written by set: the comment Rigg wrote when it added the member.
    void remove(std::string_view pointer, const std::vector<std::string>& comments);

private:
    struct Style {
        std::string newline = "\n";
        std::string indent = "  ";
        std::size_t width = 110;
    };
    struct Edit {
        std::size_t offset;
        std::size_t length;
        std::string text;
    };

    void parse();
    [[nodiscard]] std::optional<std::size_t> find(const std::vector<std::string>& tokens) const;
    void apply(std::vector<Edit> edits, const json& expected, std::string_view what);
    void insert_child(std::size_t parent, std::size_t at, const std::string& key, const ordered_json& value,
                      const json& expected, const std::string& comment = {});
    [[nodiscard]] std::string comment_lines(const std::string& comment, const std::string& indent) const;

    [[nodiscard]] std::string format(const ordered_json& value, const std::string& indent,
                                     std::size_t column) const;
    [[nodiscard]] std::size_t line_start(std::size_t pos) const;
    [[nodiscard]] std::string line_indent(std::size_t pos) const;
    [[nodiscard]] bool first_on_line(std::size_t pos) const;
    [[nodiscard]] std::size_t comma_after(std::size_t pos) const;
    [[nodiscard]] std::optional<std::size_t> rest_of_line(std::size_t pos) const;
    [[nodiscard]] std::size_t line_break_end(std::size_t pos) const;

    std::string text_;
    std::string source_;
    json value_;
    std::vector<detail::Node> nodes_;
    Style style_;
};

/// Splits a JSON pointer into its tokens, undoing "~1" ('/') and "~0" ('~'). Throws
/// rigg::Error if it is neither empty nor starts with '/'.
[[nodiscard]] std::vector<std::string> split_pointer(std::string_view pointer);

/// Writes tokens as a JSON pointer.
[[nodiscard]] std::string make_pointer(const std::vector<std::string>& tokens);

/// Escapes one token for a JSON pointer: "flukt.rigg" stays, "a/b" becomes "a~1b".
[[nodiscard]] std::string escape_token(std::string_view token);

/// Names a place as Flukt's messages do: "/setup/models/drag/cd" is "setup.models.drag.cd",
/// "/profiles/nominal/phases/2/until" is "profiles.nominal.phases[2].until". Every token that
/// is a number counts as an index here.
[[nodiscard]] std::string describe_pointer(std::string_view pointer);

/// The value at a JSON pointer in a plain JSON value, or null if there is none.
[[nodiscard]] const json* lookup(const json& value, std::string_view pointer);

} // namespace rigg::jsonc
