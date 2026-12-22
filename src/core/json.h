// src/core/json.h - the little JSON that talking to an AI service takes: a reader of any value, and a string written.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace ohm {

struct Json {
    enum class Kind { Null, Bool, Number, String, Array, Object } kind = Kind::Null;
    double number = 0;                                      ///< of a Bool too: 0 or 1
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;
    /// A member or an item; a Null when there is none, so that they can be chained.
    const Json& operator[](const char* name) const;
    const Json& at(size_t i) const;
    bool null() const { return kind == Kind::Null; }
};
/// False when the text is not one JSON value (or is nested deeper than 64).
bool readJson(const std::string& text, Json& out);
/// The text in quotes; what is not UTF-8 in it becomes a question mark.
std::string jsonString(const std::string& text);
std::string base64(const std::string& bytes);

}  // namespace ohm
