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
        else if (key == "keys") s.keys = value;
        else if (key == "about") s.about = value;
        else if (key == "key") s.keyNeeded = value == "needed";
        else if (key == "model") {
            std::istringstream p(value);
            std::string word;
            AiModel m;
            p >> m.name;
            const bool named = !m.name.empty();
            if (p >> word && word != "fallback") {   // two numbers, then perhaps the word
                std::istringstream one(word);
                if (!(one >> m.priceIn) || !(p >> m.priceOut) || m.priceIn < 0 || m.priceOut < 0) m.priceIn = m.priceOut = 0, warnings.push_back("AI services: the price of " + m.name + " is not two numbers");
                p >> word;
            }
            m.fallback = word == "fallback";
            if (named) s.models.push_back(m);
        } else warnings.push_back("AI services: " + s.name + " has an unknown line: " + line.substr(0, 60));
    }
    std::vector<AiService> good;
    for (const AiService& s : all) {
        if (const std::string wrong = s.url.empty() ? "" : serviceUrlError(s.url); !wrong.empty()) {
            warnings.push_back("AI services: " + s.name + " cannot be used: " + wrong);
            continue;
        }
        const auto same = std::find_if(good.begin(), good.end(), [&](const AiService& g) { return g.name == s.name; });
        if (same != good.end()) *same = s;
        else good.push_back(s);
    }
    return good;
}

bool AiService::claude() const {
    const std::string tail = "/messages";
    return url.size() > tail.size() && url.compare(url.size() - tail.size(), tail.size(), tail) == 0;
}

AiService configuredService(const std::vector<AiService>& all, const std::string& name, const std::string& address, const std::string& model) {
    const auto it = std::find_if(all.begin(), all.end(), [&](const AiService& s) { return !name.empty() && s.name == name; });
    if (it == all.end()) return {};
    AiService s = *it;
    if (!address.empty()) s.url = address;
    const auto known = std::find_if(s.models.begin(), s.models.end(), [&](const AiModel& m) { return m.name == model; });
    if (known != s.models.end() && s.url == it->url) s.model = *known;   // elsewhere it may cost something else
    else s.model.name = model;
    return s;
}

std::string serviceMissing(const AiService& s, bool keyKept) {
    if (s.name.empty()) return "No AI is set up";
    if (s.url.empty()) return "Enter the address of the provider";
    if (const std::string wrong = serviceUrlError(s.url); !wrong.empty()) return wrong;
    if (s.keyNeeded && !keyKept) return "Enter your key for " + s.name;
    if (s.model.name.empty() && !serviceLocal(s.url)) return "Choose the model that answers";
    return {};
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

std::string serviceUrl(const std::string& typed, bool claude) {
    std::string t = spiceTrim(typed);
    if (t.empty()) return t;
    if (t.find("://") == std::string::npos) t = (serviceLocal("http://" + t) ? "http://" : "https://") + t;
    while (!t.empty() && t.back() == '/') t.pop_back();
    std::string scheme, host, path;
    if (!parts(t, scheme, host, path)) return t;
    const std::string way = claude ? "/messages" : "/chat/completions";
    if (path.empty()) return t + "/v1" + way;
    const size_t last = path.rfind('/');   // a base address ends in its version: /v1, /api/v1, /v1beta/openai
    const std::string end = path.substr(last + 1);
    const bool base = end == "openai" || (end.size() >= 2 && end[0] == 'v' && std::isdigit(static_cast<unsigned char>(end[1])));
    return base ? t + way : t;
}

std::string modelsUrl(const std::string& url) {
    for (const std::string tail : { "/chat/completions", "/messages" })
        if (url.size() > tail.size() && url.compare(url.size() - tail.size(), tail.size(), tail) == 0) return url.substr(0, url.size() - tail.size()) + "/models";
    return url + "/models";
}

std::vector<std::string> modelNames(const std::string& body) {
    Json j;
    std::vector<std::string> out;
    if (!readJson(body, j)) return out;
    for (const Json& m : j["data"].items)
        if (const std::string& id = m["id"].text; !id.empty() && id.size() < 200 && std::none_of(id.begin(), id.end(), [](char c) { return static_cast<unsigned char>(c) < 32; })) out.push_back(id);
    return out;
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
    if (s.claude() && d.bytes.size() > 23u << 20) return d.name + " is larger than 23 MB, the most that can be sent: look for a smaller one, or print the pages with the values to a new PDF";
    if (s.claude() && d.pages.size() > 600) return d.name + " has more than 600 pages, the most that can be read: print the pages with the values to a new PDF";
    if (!s.claude() && !d.hasText()) return d.name + " has no text in it, only pictures of pages, and gets sent as text: Claude can read it, or a PDF with text in it will do";
    return {};
}

std::pair<double, double> askTokens(const AiService& s, const Datasheet& d, size_t questionLetters) {
    size_t letters = questionLetters;
    for (const std::string& p : d.pages) letters += p.size();
    const double n = static_cast<double>(std::max<size_t>(1, d.pages.size())), text = static_cast<double>(letters);
    // Claude also sees each page as a picture, of up to 1568 tokens.
    const double low = text / 4 + (s.claude() ? 1200 * n : 0), high = text / 2 + (s.claude() ? 1900 * n : 0) + 1000;
    return { low, high };
}

std::pair<double, double> askCost(const AiService& s, const Datasheet& d, size_t questionLetters) {
    const auto [low, high] = askTokens(s, d, questionLetters);
    return { (low * s.model.priceIn + 1500 * s.model.priceOut) / 1e6, (high * s.model.priceIn + 10000 * s.model.priceOut) / 1e6 };
}

std::string moneyText(double dollars) {
    if (dollars < 0.01) return "less than a cent";
    char b[40];
    std::snprintf(b, sizeof b, "$%.2f", dollars);
    return b;
}

}  // namespace ohm
