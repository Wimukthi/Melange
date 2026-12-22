// src/core/sch_service.cpp - service.h: the file of services, addresses, and what asking one costs.
#include "service.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "json.h"
#include "sim_spice.h"

namespace ohm {

std::vector<AiService> readServices(const std::string& file, std::vector<std::string>& warnings) {
    std::vector<AiService> all;
    std::istringstream in(file);
    bool on = false;
    for (std::string line; std::getline(in, line);) {
        line = spiceTrim(line);
        if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
            on = true;
            all.emplace_back();
            all.back().name = spiceTrim(line.substr(1, line.size() - 2));
            continue;
        }
        const size_t eq = line.find('=');
        if (!on || line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        AiService& s = all.back();
        const std::string key = spiceTrim(line.substr(0, eq)), value = spiceTrim(line.substr(eq + 1));
        if (key == "url") s.url = value;
        else if (key == "speaks") s.speaks = value;
        else if (key == "model") s.model = value;
        else if (key == "effort") s.effort = value;
        else if (key == "keys") s.keys = value;
        else if (key == "about") s.about = value;
        else if (key == "key") s.keyNeeded = value == "needed";
        else if (key == "address") s.address = value == "yes";
        else if (key == "price") {
            std::istringstream p(value);
            if (!(p >> s.priceIn >> s.priceOut) || s.priceIn < 0 || s.priceOut < 0) s.priceIn = s.priceOut = 0, warnings.push_back("AI services: the price of " + s.name + " is not two numbers");
        } else warnings.push_back("AI services: " + s.name + " has an unknown line: " + line.substr(0, 60));
    }
    std::vector<AiService> good;
    for (const AiService& s : all) {
        std::string wrong = serviceUrlError(s.url);
        if (wrong.empty() && s.speaks != "claude" && s.speaks != "chat") wrong = "speaks must be claude or chat";
        if (wrong.empty() && s.speaks == "claude" && s.model.empty()) wrong = "it needs a model";
        if (!wrong.empty()) {
            warnings.push_back("AI services: " + s.name + " cannot be used: " + wrong);
            continue;
        }
        const auto same = std::find_if(good.begin(), good.end(), [&](const AiService& g) { return g.name == s.name; });
        if (same != good.end()) *same = s;
        else good.push_back(s);
    }
    return good;
}

namespace {

/// "https" or "http" and what follows, up to the path; false when it is neither or holds what no plain address does.
bool parts(const std::string& url, std::string& scheme, std::string& host, std::string& path) {
    const size_t mark = url.find("://");
    if (mark == std::string::npos) return false;
    scheme.clear();
    for (const char c : url.substr(0, mark)) scheme += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const size_t from = mark + 3, end = std::min(url.find_first_of("/?#\\", from), url.size());
    host.clear();
    for (const char c : url.substr(from, end - from)) host += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    path = url.substr(end);
    if ((scheme != "https" && scheme != "http") || host.empty() || host[0] == ':') return false;
    if (std::any_of(url.begin(), url.end(), [](char c) { return static_cast<unsigned char>(c) <= 32 || static_cast<unsigned char>(c) > 126; })) return false;
    const auto plain = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_' || c == ':' || c == '[' || c == ']'; };
    return std::all_of(host.begin(), host.end(), plain) && (path.empty() || path[0] == '/');   // no name before an @, no other tricks
}

}  // namespace

std::string serviceHost(const std::string& url) {
    std::string scheme, host, path;
    return parts(url, scheme, host, path) ? host : std::string();
}

bool serviceLocal(const std::string& url) {
    std::string h = serviceHost(url);
    if (h.rfind("[::1]", 0) == 0 && (h.size() == 5 || h[5] == ':')) return true;
    h = h.substr(0, h.find(':'));
    if (h == "localhost") return true;
    std::istringstream in(h);   // 127. and three more numbers
    int n = 0;
    for (std::string part; std::getline(in, part, '.'); ++n)
        if (part.empty() || part.size() > 3 || part.find_first_not_of("0123456789") != std::string::npos || (n == 0 && part != "127")) return false;
    return n == 4 && h.back() != '.';
}

std::string serviceUrlError(const std::string& url) {
    std::string scheme, host, path;
    if (!parts(url, scheme, host, path)) return "\"" + url.substr(0, 80) + "\" is not an address, such as http://127.0.0.1:8080";
    if (scheme == "http" && !serviceLocal(url)) return "http is only for this computer; another one needs https, so that nobody on the way can read along";
    return {};
}

std::string serviceUrl(const std::string& typed) {
    std::string t = spiceTrim(typed);
    if (t.empty()) return t;
    if (t.find("://") == std::string::npos) t = (serviceLocal("http://" + t) ? "http://" : "https://") + t;
    while (!t.empty() && t.back() == '/') t.pop_back();
    std::string scheme, host, path;
    if (!parts(t, scheme, host, path)) return t;
    if (path.empty()) return t + "/v1/chat/completions";
    return path == "/v1" ? t + "/chat/completions" : t;
}

std::string modelsUrl(const std::string& url) {
    const std::string tail = "/chat/completions";
    const std::string base = url.size() > tail.size() && url.compare(url.size() - tail.size(), tail.size(), tail) == 0 ? url.substr(0, url.size() - tail.size()) : url;
    return base + "/models";
}

std::string firstModel(const std::string& body) {
    Json j;
    return readJson(body, j) ? j["data"].at(0)["id"].text : std::string();
}

std::string keyError(const std::string& key) {
    if (key.size() < 4) return "That is too short for a key";
    if (key.size() > 1000) return "That is too long for a key";
    if (std::any_of(key.begin(), key.end(), [](char c) { return static_cast<unsigned char>(c) <= 32 || static_cast<unsigned char>(c) > 126; }))
        return "A key has no spaces and only plain letters, digits and signs: copy it again";
    return {};
}

bool Datasheet::hasText() const {
    return std::any_of(pages.begin(), pages.end(), [](const std::string& p) { return p.size() > 20; });
}

std::string datasheetError(const AiService& s, const Datasheet& d) {
    if (!d.error.empty()) return d.error;
    if (!d.has()) return "Choose the datasheet first";
    if (s.speaks == "claude" && d.bytes.size() > 23u << 20) return d.name + " is larger than 23 MB, the most that can be sent: look for a smaller one, or print the pages with the values to a new PDF";
    if (s.speaks == "claude" && d.pages.size() > 600) return d.name + " has more than 600 pages, the most that can be read: print the pages with the values to a new PDF";
    if (s.speaks != "claude" && !d.hasText()) return d.name + " has no text in it, only pictures of pages: this model cannot read it, Claude can";
    return {};
}

std::pair<double, double> askCost(const AiService& s, const Datasheet& d, size_t questionLetters) {
    size_t letters = questionLetters;
    for (const std::string& p : d.pages) letters += p.size();
    const double n = static_cast<double>(std::max<size_t>(1, d.pages.size())), text = static_cast<double>(letters);
    // Claude also sees each page as a picture, of up to 1568 tokens.
    const double low = text / 4 + (s.speaks == "claude" ? 1200 * n : 0), high = text / 2 + (s.speaks == "claude" ? 1900 * n : 0) + 1000;
    return { (low * s.priceIn + 1500 * s.priceOut) / 1e6, (high * s.priceIn + 10000 * s.priceOut) / 1e6 };
}

std::string moneyText(double dollars) {
    if (dollars < 0.01) return "less than a cent";
    char b[40];
    std::snprintf(b, sizeof b, "$%.2f", dollars);
    return b;
}

}  // namespace ohm
