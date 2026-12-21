// Part of the Krolmeister Project (2019-2026).

#include "json.h"

#include <cstdlib>

#include "bytes.h"

namespace krol {

namespace {

struct Parser {
    const std::string& s;
    size_t p = 0;

    [[noreturn]] void fail(const char* what) const { throw Error(std::string("bad JSON: ") + what); }

    void space() {
        while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) ++p;
    }

    bool take(char c) {
        space();
        if (p < s.size() && s[p] == c) {
            ++p;
            return true;
        }
        return false;
    }

    void literal(const char* word) {
        for (const char* c = word; *c; ++c) {
            if (p >= s.size() || s[p] != *c) fail("unknown literal");
            ++p;
        }
    }

    std::string text() {
        std::string out;
        while (true) {
            if (p >= s.size()) fail("unterminated string");
            char c = s[p++];
            if (c == '"') return out;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (p >= s.size()) fail("unterminated escape");
            c = s[p++];
            switch (c) {
                case 'n': out.push_back('\n'); break;
                case 't': out.push_back('\t'); break;
                case 'r': out.push_back('\r'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'u': {
                    if (p + 4 > s.size()) fail("short unicode escape");
                    unsigned code = unsigned(std::strtoul(s.substr(p, 4).c_str(), nullptr, 16));
                    p += 4;
                    // Encode as UTF-8. Surrogate pairs are not combined; manifests do not use them.
                    if (code < 0x80) {
                        out.push_back(char(code));
                    } else if (code < 0x800) {
                        out.push_back(char(0xC0 | (code >> 6)));
                        out.push_back(char(0x80 | (code & 0x3F)));
                    } else {
                        out.push_back(char(0xE0 | (code >> 12)));
                        out.push_back(char(0x80 | ((code >> 6) & 0x3F)));
                        out.push_back(char(0x80 | (code & 0x3F)));
                    }
                    break;
                }
                default: out.push_back(c);
            }
        }
    }

    Json value(int depth) {
        if (depth > 64) fail("nested too deeply");
        space();
        if (p >= s.size()) fail("unexpected end");
        Json v;
        const char c = s[p];
        if (c == '{') {
            ++p;
            v.type = Json::Type::Object;
            if (take('}')) return v;
            do {
                space();
                if (p >= s.size() || s[p] != '"') fail("expected a key");
                ++p;
                std::string key = text();
                if (!take(':')) fail("expected ':'");
                v.object.emplace_back(std::move(key), value(depth + 1));
            } while (take(','));
            if (!take('}')) fail("expected '}'");
        } else if (c == '[') {
            ++p;
            v.type = Json::Type::Array;
            if (take(']')) return v;
            do {
                v.array.push_back(value(depth + 1));
            } while (take(','));
            if (!take(']')) fail("expected ']'");
        } else if (c == '"') {
            ++p;
            v.type = Json::Type::String;
            v.string = text();
        } else if (c == 't') {
            literal("true");
            v.type = Json::Type::Bool;
            v.boolean = true;
        } else if (c == 'f') {
            literal("false");
            v.type = Json::Type::Bool;
        } else if (c == 'n') {
            literal("null");
        } else {
            const char* start = s.c_str() + p;
            char* end = nullptr;
            v.number = std::strtod(start, &end);
            if (end == start) fail("unexpected character");
            p += size_t(end - start);
            v.type = Json::Type::Number;
        }
        return v;
    }
};

}  // namespace

Json Json::parse(const std::string& text) {
    Parser parser{text};
    Json v = parser.value(0);
    parser.space();
    if (parser.p != text.size()) parser.fail("trailing characters");
    return v;
}

const Json& Json::operator[](const std::string& key) const {
    static const Json null;
    if (type == Type::Object) {
        for (const auto& kv : object) {
            if (kv.first == key) return kv.second;
        }
    }
    return null;
}

}  // namespace krol
