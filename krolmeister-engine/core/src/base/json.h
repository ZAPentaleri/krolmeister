// Part of the Krolmeister Project (2019-2026).

// A small JSON reader, enough for package manifests.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace krol {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Json> array;
    std::vector<std::pair<std::string, Json>> object;

    static Json parse(const std::string& text);  // throws Error on bad input

    bool isNull() const { return type == Type::Null; }
    // Member of an object, or a shared null value if absent or not an object.
    const Json& operator[](const std::string& key) const;
    std::string str(const std::string& fallback = "") const { return type == Type::String ? string : fallback; }
    int64_t integer(int64_t fallback = 0) const { return type == Type::Number ? int64_t(number) : fallback; }
};

}  // namespace krol
