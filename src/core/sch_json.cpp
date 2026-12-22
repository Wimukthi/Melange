// src/core/sch_json.cpp - json.h.
#include "json.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace ohm {

namespace {

const Json kNone;

void addUtf8(std::string& s, uint32_t c) {
    if (c < 0x80) s += static_cast<char>(c);
    else if (c < 0x800) s += static_cast<char>(0xC0 | (c >> 6)), s += static_cast<char>(0x80 | (c & 63));
    else if (c < 0x10000) s += static_cast<char>(0xE0 | (c >> 12)), s += static_cast<char>(0x80 | ((c >> 6) & 63)), s += static_cast<char>(0x80 | (c & 63));
    else s += static_cast<char>(0xF0 | (c >> 18)), s += static_cast<char>(0x80 | ((c >> 12) & 63)), s += static_cast<char>(0x80 | ((c >> 6) & 63)), s += static_cast<char>(0x80 | (c & 63));
}

struct Reader {
    const std::string& t;
    size_t at = 0;

    void space() {
        while (at < t.size() && (t[at] == ' ' || t[at] == '\t' || t[at] == '\r' || t[at] == '\n')) ++at;
    }
    bool take(char c) {
        space();
        if (at >= t.size() || t[at] != c) return false;
        ++at;
        return true;
    }
    bool word(const char* w) {
        const size_t n = std::strlen(w);
        if (t.compare(at, n, w) != 0) return false;
        at += n;
        return true;
    }
    bool four(uint32_t& c) {
        if (at + 4 > t.size()) return false;
        c = 0;
        for (int k = 0; k < 4; ++k) {
            const char h = t[at++];
            const int v = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
            if (v < 0) return false;
            c = c * 16 + static_cast<uint32_t>(v);
        }
        return true;
    }
    bool string(std::string& out) {
        if (!take('"')) return false;
        while (at < t.size()) {
            const char c = t[at++];
            if (c == '"') return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (at >= t.size()) return false;
            const char e = t[at++];
            uint32_t u = 0, low = 0;
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case '"': case '\\': case '/': out += e; break;
                case 'u':
                    if (!four(u)) return false;
                    if (u >= 0xD800 && u < 0xDC00 && t.compare(at, 2, "\\u") == 0) {
                        at += 2;
                        if (!four(low)) return false;
                        u = low >= 0xDC00 && low < 0xE000 ? 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00) : 0xFFFD;
                    } else if (u >= 0xD800 && u < 0xE000) {
                        u = 0xFFFD;
                    }
                    addUtf8(out, u);
                    break;
                default: return false;
            }
        }
        return false;
    }
    bool value(Json& v, int depth) {
        space();
        if (at >= t.size() || depth > 64) return false;
        const char c = t[at];
        if (c == '"') return v.kind = Json::Kind::String, string(v.text);
        if (c == '{') {
            ++at;
            v.kind = Json::Kind::Object;
            if (take('}')) return true;
            do {
                std::pair<std::string, Json> m;
                if (!string(m.first) || !take(':') || !value(m.second, depth + 1)) return false;
                v.members.push_back(std::move(m));
            } while (take(','));
            return take('}');
        }
        if (c == '[') {
            ++at;
            v.kind = Json::Kind::Array;
            if (take(']')) return true;
            do {
                v.items.emplace_back();
                if (!value(v.items.back(), depth + 1)) return false;
            } while (take(','));
            return take(']');
        }
        if (c == 't' || c == 'f') return v.kind = Json::Kind::Bool, v.number = c == 't' ? 1 : 0, word(c == 't' ? "true" : "false");
        if (c == 'n') return word("null");
        const size_t end = std::min(t.find_first_not_of("+-0123456789.eE", at), t.size());
        const std::string n = t.substr(at, end - at);
        char* stop = nullptr;
        v.kind = Json::Kind::Number;
        v.number = std::strtod(n.c_str(), &stop);
        at = end;
        return !n.empty() && *stop == 0;
    }
};

/// How many bytes the UTF-8 letter at i has, 0 when it is none.
size_t letterAt(const std::string& s, size_t i) {
    const auto b = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
    const size_t n = b(i) < 0x80 ? 1 : b(i) >= 0xC2 && b(i) < 0xE0 ? 2 : b(i) >= 0xE0 && b(i) < 0xF0 ? 3 : b(i) >= 0xF0 && b(i) < 0xF5 ? 4 : 0;
    if (n == 0 || i + n > s.size()) return 0;
    for (size_t k = 1; k < n; ++k)
        if ((b(i + k) & 0xC0) != 0x80) return 0;
    if (n == 3 && ((b(i) == 0xE0 && b(i + 1) < 0xA0) || (b(i) == 0xED && b(i + 1) >= 0xA0))) return 0;
    if (n == 4 && ((b(i) == 0xF0 && b(i + 1) < 0x90) || (b(i) == 0xF4 && b(i + 1) >= 0x90))) return 0;
    return n;
}

}  // namespace

const Json& Json::operator[](const char* name) const {
    for (const auto& [n, v] : members)
        if (n == name) return v;
    return kNone;
}

const Json& Json::at(size_t i) const { return i < items.size() ? items[i] : kNone; }

bool readJson(const std::string& text, Json& out) {
    out = Json{};
    Reader r{ text };
    if (!r.value(out, 0)) return false;
    r.space();
    return r.at == text.size();
}

std::string jsonString(const std::string& text) {
    static const char kHex[] = "0123456789abcdef";
    std::string s = "\"";
    s.reserve(text.size() + text.size() / 16 + 2);
    for (size_t i = 0; i < text.size();) {
        const size_t n = letterAt(text, i);
        const char c = text[i];
        if (n == 0) s += '?', ++i;
        else if (n > 1) s.append(text, i, n), i += n;
        else {
            if (c == '"' || c == '\\') s += '\\', s += c;
            else if (c == '\n') s += "\\n";
            else if (static_cast<unsigned char>(c) < 0x20) s += "\\u00", s += kHex[c >> 4], s += kHex[c & 15];
            else s += c;
            ++i;
        }
    }
    return s + "\"";
}

std::string base64(const std::string& bytes) {
    static const char kSet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string s;
    s.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const auto b = [&](size_t k) { return k < bytes.size() ? static_cast<uint32_t>(static_cast<unsigned char>(bytes[k])) : 0u; };
        const uint32_t v = (b(i) << 16) | (b(i + 1) << 8) | b(i + 2);
        s += kSet[v >> 18];
        s += kSet[(v >> 12) & 63];
        s += i + 1 < bytes.size() ? kSet[(v >> 6) & 63] : '=';
        s += i + 2 < bytes.size() ? kSet[v & 63] : '=';
    }
    return s;
}

}  // namespace ohm
