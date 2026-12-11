// src/app/update.cpp - see update.h.
#include "update.h"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <cctype>

namespace ohm {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool version(std::string t, std::array<int, 4>& out) {
    out = {};
    if (!t.empty() && (t[0] == 'v' || t[0] == 'V')) t.erase(0, 1);
    size_t part = 0;
    int digits = 0;
    if (t.empty()) return false;
    for (const char c : t) {
        if (c == '.') {
            if (digits == 0 || ++part >= out.size()) return false;
            digits = 0;
        } else if (c >= '0' && c <= '9' && ++digits <= 6) {
            out[part] = out[part] * 10 + (c - '0');
        } else {
            return false;
        }
    }
    return digits > 0;
}

/// The string at its opening quote, "" when it does not read.
std::string stringAt(const std::string& t, size_t quote) {
    std::string out;
    for (size_t i = quote + 1; i < t.size(); ++i) {
        if (t[i] == '"') return out;
        if (t[i] != '\\') {
            out += t[i];
            continue;
        }
        if (++i >= t.size()) break;
        if (t[i] == 'u') {   // nothing read here has any
            out += '?';
            i += 4;
        } else {
            out += t[i] == 'n' ? '\n' : t[i] == 't' ? '\t' : t[i];
        }
    }
    return {};
}

/// Where the value of the first property of this name begins, npos for none.
size_t valueOf(const std::string& t, const std::string& name) {
    const std::string quoted = "\"" + name + "\"";
    size_t at = t.find(quoted);
    if (at == std::string::npos) return at;
    at = t.find_first_not_of(" \t\r\n", at + quoted.size());
    if (at == std::string::npos || t[at] != ':') return std::string::npos;
    return t.find_first_not_of(" \t\r\n", at + 1);
}

std::string property(const std::string& t, const std::string& name) {
    const size_t at = valueOf(t, name);
    return at != std::string::npos && t[at] == '"' ? stringAt(t, at) : std::string();
}

/// The bracket that closes the one at `open`, npos for none; strings are passed over.
size_t closing(const std::string& t, size_t open) {
    int depth = 0;
    bool inString = false;
    for (size_t i = open; i < t.size(); ++i) {
        if (inString) {
            if (t[i] == '\\') ++i;
            else if (t[i] == '"') inString = false;
        } else if (t[i] == '"') {
            inString = true;
        } else if (t[i] == '[' || t[i] == '{') {
            ++depth;
        } else if ((t[i] == ']' || t[i] == '}') && --depth == 0) {
            return i;
        }
    }
    return std::string::npos;
}

/// The name becomes a file's: plain, of this program, for this machine.
bool installerName(const std::string& name) {
    for (const char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '-' && c != '_') return false;
    const std::string l = lower(name);
    return name.size() < 100 && l.rfind("melangesetup-", 0) == 0 && l.size() > 4 && l.find("..") == std::string::npos && l.compare(l.size() - 4, 4, ".exe") == 0;
}

}  // namespace

int compareVersions(const std::string& a, const std::string& b) {
    std::array<int, 4> x, y;
    if (!version(a, x) || !version(b, y)) return 0;
    return x < y ? -1 : x > y ? 1 : 0;
}

bool validRepository(const std::string& r) {
    const size_t slash = r.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 == r.size() || r.size() > 120 || r.find('/', slash + 1) != std::string::npos) return false;
    return std::all_of(r.begin(), r.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '/'; });
}

bool readRelease(const std::string& json, const std::string& repository, const std::string& current, Release& out, std::string& message) {
    message.clear();
    out = {};
    out.version = property(json, "tag_name");
    if (!out.version.empty() && (out.version[0] == 'v' || out.version[0] == 'V')) out.version.erase(0, 1);
    std::array<int, 4> v;
    if (!version(out.version, v)) {
        message = "GitHub's answer names no version.";
        return false;
    }
    if (compareVersions(out.version, current) <= 0) return false;
    const size_t list = valueOf(json, "assets");
    const size_t end = list == std::string::npos || json[list] != '[' ? std::string::npos : closing(json, list);
    for (size_t at = list; end != std::string::npos;) {
        at = json.find('{', at + 1);
        if (at == std::string::npos || at > end) break;
        const size_t close = closing(json, at);
        if (close == std::string::npos) break;
        const std::string asset = json.substr(at, close - at + 1);
        at = close;
        out.file = property(asset, "name");
        if (!installerName(out.file)) continue;
        out.url = property(asset, "browser_download_url");
        out.digest = property(asset, "digest");
        const std::string base = "https://github.com/" + repository + "/releases/download/";
        if (lower(out.url).rfind(lower(base), 0) != 0 || lower(out.digest).rfind("sha256:", 0) != 0) break;
        return true;
    }
    message = "Version " + out.version + " is there, but without an installer that can be checked.";
    return false;
}

std::string sha256(const std::string& bytes) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return {};
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::array<UCHAR, 32> sum{};
    bool ok = BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    for (size_t at = 0; ok && at < bytes.size();) {
        const ULONG n = static_cast<ULONG>(std::min<size_t>(bytes.size() - at, 1u << 20));
        ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data() + at)), n, 0) >= 0;
        at += n;
    }
    ok = ok && BCryptFinishHash(hash, sum.data(), static_cast<ULONG>(sum.size()), 0) >= 0;
    if (hash != nullptr) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) return {};
    std::string out;
    for (const UCHAR b : sum) {
        out += "0123456789abcdef"[b >> 4];
        out += "0123456789abcdef"[b & 15];
    }
    return out;
}

bool digestFits(const std::string& bytes, const std::string& digest) {
    const std::string sum = sha256(bytes);
    return !sum.empty() && lower(digest) == "sha256:" + sum;
}

}  // namespace ohm
