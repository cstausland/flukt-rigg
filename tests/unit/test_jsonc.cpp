// The JSONC editor: parsing, reading, and edits that keep everything they do not change.

#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>

#include <flukt/io/json.hpp>

#include <doctest/doctest.h>

#include <string>

using rigg::jsonc::Document;
using rigg::jsonc::json;

namespace {

std::string error_of(const std::string& text) {
    try {
        Document doc(text, "file.jsonc");
    } catch (const rigg::Error& e) {
        return e.what();
    }
    return {};
}

} // namespace

TEST_CASE("jsonc: values, comments and positions") {
    const std::string text = "// head\n{\n  \"a\": 1, /* inline */ \"b\": [true, false, null],\n"
                             "  \"c\": { \"d\": \"x\\u00e9\\n\" }, // tail\n  \"e\": -1.5e3\n}\n";
    const Document doc(text, "t");
    CHECK(doc.text() == text);
    CHECK(doc.value() == flukt::parse_json(text, "t"));
    CHECK(doc.get("/c/d") == json("x\xc3\xa9\n"));
    CHECK(doc.get("/b/1") == json(false));
    CHECK_FALSE(doc.get("/b/3").has_value());
    CHECK_FALSE(doc.get("/zz").has_value());
    CHECK(doc.contains("/e"));
    CHECK(doc.position("/b") == std::pair<int, int>(3, 29));
    CHECK(doc.get("")->is_object());
}

TEST_CASE("jsonc: errors name the line and the column") {
    CHECK(error_of("{\n  \"a\": 1,\n}") == "file.jsonc:3:1: a comma after the last member: remove it");
    CHECK(error_of("[1, 2,]") == "file.jsonc:1:7: a comma after the last element: remove it");
    CHECK(error_of("{ \"a\": 1, \"a\": 2 }") == "file.jsonc:1:11: the key \"a\" is given twice in this object");
    CHECK(error_of("{ \"a\": 01 }").find("unexpected") == std::string::npos);
    CHECK(error_of("{ \"a\": 01 }").find("file.jsonc:1:9") == 0);
    CHECK(error_of("").find("the file is empty") != std::string::npos);
    CHECK(error_of("{ /* open").find("without its closing */") != std::string::npos);
    CHECK(error_of("{ \"a\": tru }").find("expected a value") != std::string::npos);
    CHECK(error_of("{ \"a\": \"\xff\" }").find("not UTF-8") != std::string::npos);
    CHECK(error_of("{ \"a\": \"\\ud800\" }").find("surrogate") != std::string::npos);
    CHECK(error_of("{} x").find("after the end") != std::string::npos);
}

TEST_CASE("jsonc: the same value as Flukt's reader, for every Flukt example") {
    rigg::DiskFiles files;
    const std::string root = RIGG_FLUKT_SOURCE_DIR "/examples";
    int count = 0;
    for (const std::string& path : files.list(root)) {
        if (path.size() < 6 || path.substr(path.size() - 6) != ".jsonc") {
            continue;
        }
        const std::string text = *files.read(rigg::join_path(root, path));
        INFO(path);
        const Document doc(text, path);
        CHECK(doc.value() == flukt::parse_json(text, path));
        ++count;
    }
    CHECK(count > 20);
}

TEST_CASE("jsonc: setting a value changes only its text") {
    const std::string text = "{\n  // The mass.\n  \"mass\": 25.0, // kg\n  \"name\": \"Rocket\"\n}\n";
    Document doc(text);
    doc.set("/mass", 30);
    CHECK(doc.text() == "{\n  // The mass.\n  \"mass\": 30, // kg\n  \"name\": \"Rocket\"\n}\n");
    doc.set("/name", "New rocket");
    CHECK(doc.text() == "{\n  // The mass.\n  \"mass\": 30, // kg\n  \"name\": \"New rocket\"\n}\n");
    const std::string before = doc.text();
    doc.set("/name", "New rocket");  // the same value: nothing changes
    CHECK(doc.text() == before);
    doc.set("/mass", json::array({1, 2, 3}));
    CHECK(doc.text() == "{\n  // The mass.\n  \"mass\": [1, 2, 3], // kg\n  \"name\": \"New rocket\"\n}\n");
    doc.set("", json::object({{"x", 1}}));
    CHECK(doc.text() == "{ \"x\": 1 }\n");
}

TEST_CASE("jsonc: adding members follows the layout") {
    SUBCASE("multi-line object") {
        Document doc("{\n    \"a\": 1, // one\n    \"b\": 2 // two\n}");
        doc.set("/c", 3);
        CHECK(doc.text() == "{\n    \"a\": 1, // one\n    \"b\": 2, // two\n    \"c\": 3\n}");
    }
    SUBCASE("inline object") {
        Document doc("{ \"m\": { \"type\": \"j2\" } }");
        doc.set("/m/degree", 2);
        CHECK(doc.text() == "{ \"m\": { \"type\": \"j2\", \"degree\": 2 } }");
    }
    SUBCASE("empty object") {
        Document doc("{\n  \"setup\": {}\n}");
        doc.set("/setup/variables/cna", "cna_tunnel");
        CHECK(doc.text() == "{\n  \"setup\": { \"variables\": { \"cna\": \"cna_tunnel\" } }\n}");
    }
    SUBCASE("objects on the way") {
        Document doc("{\n  \"name\": \"x\"\n}\n");
        doc.set("/extensions/flukt.rigg", json::object({{"template", "rocket.passive_axisymmetric"}, {"version", 1}}));
        CHECK(doc.text() == "{\n  \"name\": \"x\",\n  \"extensions\": { \"flukt.rigg\": { \"template\": "
                            "\"rocket.passive_axisymmetric\", \"version\": 1 } }\n}\n");
    }
    SUBCASE("a long value goes on several lines") {
        Document doc("{\n  \"a\": 1\n}");
        json table = json::object();
        table["axes"] = json::array({json::array()});
        for (int i = 0; i < 40; ++i) {
            table["axes"][0].push_back(i * 0.05);
        }
        table["values"] = json::array({0.3, 0.4});
        doc.set("/t", table);
        CHECK(doc.get("/t") == table);
        CHECK(doc.text().find("\n  \"t\": {\n    \"axes\": [\n      [\n") != std::string::npos);
        CHECK(Document(doc.text()).value() == doc.value());
    }
    SUBCASE("the brace on the last member's line") {
        Document doc("{\n  \"a\": 1 }");
        doc.set("/b", 2);
        CHECK(doc.text() == "{\n  \"a\": 1,\n  \"b\": 2 }");
    }
    SUBCASE("an empty object with a comment in it") {
        Document doc("{\n  \"m\": {\n    // nothing yet\n  }\n}");
        doc.set("/m/x", 1);
        CHECK(doc.text() == "{\n  \"m\": {\n    // nothing yet\n    \"x\": 1\n  }\n}");
    }
    SUBCASE("tabs") {
        Document doc("{\n\t\"a\": {\n\t\t\"b\": 1\n\t}\n}");
        doc.set("/a/c", 2);
        CHECK(doc.text() == "{\n\t\"a\": {\n\t\t\"b\": 1,\n\t\t\"c\": 2\n\t}\n}");
    }
}

TEST_CASE("jsonc: line endings and the byte order mark stay") {
    Document doc("\xEF\xBB\xBF{\r\n  \"a\": 1\r\n}\r\n");
    doc.set("/b", json::object({{"long_key_that_makes_the_line_long", std::string(90, 'x')}}));
    CHECK(doc.text().rfind("\xEF\xBB\xBF{\r\n  \"a\": 1,\r\n  \"b\": {\r\n    \"long_key", 0) == 0);
    CHECK(doc.text().find("\r\n  }\r\n}\r\n") != std::string::npos);
    CHECK(doc.text().find('\n') == doc.text().find("\r\n") + 1);
}

TEST_CASE("jsonc: removing members") {
    const std::string text = "{\n  // a\n  \"a\": 1, // one\n  \"b\": 2,\n  \"c\": 3 // three\n}";
    SUBCASE("first") {
        Document doc(text);
        doc.remove("/a");
        CHECK(doc.text() == "{\n  // a\n  \"b\": 2,\n  \"c\": 3 // three\n}");
    }
    SUBCASE("middle") {
        Document doc(text);
        doc.remove("/b");
        CHECK(doc.text() == "{\n  // a\n  \"a\": 1, // one\n  \"c\": 3 // three\n}");
    }
    SUBCASE("last") {
        Document doc(text);
        doc.remove("/c");
        CHECK(doc.text() == "{\n  // a\n  \"a\": 1, // one\n  \"b\": 2\n}");
    }
    SUBCASE("inline") {
        Document doc("{ \"a\": 1, \"b\": 2, \"c\": 3 }");
        doc.remove("/b");
        CHECK(doc.text() == "{ \"a\": 1, \"c\": 3 }");
        doc.remove("/c");
        CHECK(doc.text() == "{ \"a\": 1 }");
        doc.remove("/a");
        CHECK(doc.text() == "{}");
    }
    SUBCASE("the only member, on its own line") {
        Document doc("{\n  \"m\": {\n    \"x\": 1\n  },\n  \"n\": 2\n}");
        doc.remove("/m/x");
        CHECK(doc.text() == "{\n  \"m\": {},\n  \"n\": 2\n}");
    }
    SUBCASE("the only member, with a comment above it") {
        Document doc("{\n  \"m\": {\n    // keep\n    \"x\": 1\n  }\n}");
        doc.remove("/m/x");
        CHECK(doc.text() == "{\n  \"m\": {\n    // keep\n  }\n}");
    }
    SUBCASE("nothing there") {
        Document doc(text);
        CHECK_THROWS_AS(doc.remove("/zz"), rigg::Error);
        CHECK_THROWS_AS(doc.remove(""), rigg::Error);
    }
}

TEST_CASE("jsonc: arrays") {
    SUBCASE("append and insert, multi-line") {
        Document doc("{\n  \"phases\": [\n    { \"name\": \"rail\" },\n    // Free flight.\n    { \"name\": \"flight\" }\n  ]\n}");
        doc.set("/phases/-", json::object({{"name", "descent"}}));
        doc.insert("/phases/1", json::object({{"name", "boost"}}));
        CHECK(doc.text() == "{\n  \"phases\": [\n    { \"name\": \"rail\" },\n    { \"name\": \"boost\" },\n"
                            "    // Free flight.\n    { \"name\": \"flight\" },\n    { \"name\": \"descent\" }\n  ]\n}");
        doc.remove("/phases/0");
        CHECK(doc.get("/phases/0/name") == json("boost"));
        doc.set("/phases/2/name", "coast");
        CHECK(doc.get("/phases") == json::parse(R"([{"name":"boost"},{"name":"flight"},{"name":"coast"}])"));
    }
    SUBCASE("inline") {
        Document doc("{ \"x\": [1, 2, 3] }");
        doc.insert("/x/0", 0);
        doc.set("/x/-", 4);
        doc.remove("/x/2");
        CHECK(doc.text() == "{ \"x\": [0, 1, 3, 4] }");
        doc.set("/x/4", 5);
        CHECK(doc.text() == "{ \"x\": [0, 1, 3, 4, 5] }");
        CHECK_THROWS_AS(doc.set("/x/9", 1), rigg::Error);
        CHECK_THROWS_AS(doc.insert("/x/9", 1), rigg::Error);
    }
    SUBCASE("empty") {
        Document doc("{ \"x\": [] }");
        doc.set("/x/-", "a");
        CHECK(doc.text() == "{ \"x\": [\"a\"] }");
    }
}

TEST_CASE("jsonc: pointers") {
    CHECK(rigg::jsonc::split_pointer("/a~1b/c~0d/") == std::vector<std::string>{"a/b", "c~d", ""});
    CHECK(rigg::jsonc::make_pointer({"a/b", "flukt.rigg"}) == "/a~1b/flukt.rigg");
    CHECK(rigg::jsonc::describe_pointer("/profiles/nominal/phases/2/until") == "profiles.nominal.phases[2].until");
    CHECK(rigg::jsonc::describe_pointer("/extensions/flukt.rigg/version") == "extensions.flukt.rigg.version");
    CHECK_THROWS_AS((void)rigg::jsonc::split_pointer("a"), rigg::Error);
    CHECK_THROWS_AS((void)rigg::jsonc::split_pointer("/~2"), rigg::Error);

    Document doc("{ \"a/b\": { \"c~d\": 1 }, \"n\": 5 }");
    CHECK(doc.get("/a~1b/c~0d") == json(1));
    CHECK_THROWS_AS(doc.set("/n/x", 1), rigg::Error);
    CHECK_THROWS_AS(doc.set("/new/0", 1), rigg::Error);
}

TEST_CASE("jsonc: editing every Flukt example keeps the rest of it") {
    // Adds the extension to each example and removes it again: the text must come back.
    rigg::DiskFiles files;
    const std::string root = RIGG_FLUKT_SOURCE_DIR "/examples";
    for (const std::string& path : files.list(root)) {
        if (path.size() < 6 || path.substr(path.size() - 6) != ".jsonc") {
            continue;
        }
        const std::string text = *files.read(rigg::join_path(root, path));
        Document doc(text, path);
        if (!doc.value().is_object() || doc.contains("/extensions")) {
            continue;
        }
        INFO(path);
        doc.set("/extensions/flukt.rigg", json::object({{"template", "x.y"}, {"version", 1}}));
        CHECK(doc.get("/extensions/flukt.rigg/template") == json("x.y"));
        doc.remove("/extensions");
        CHECK(doc.text() == text);
    }
}
