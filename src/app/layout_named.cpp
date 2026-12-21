// src/app/layout_named.cpp - the named layouts' files and their windows' places (layouts.h).
#include "layouts.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {

namespace {

namespace fs = std::filesystem;

std::string utf8(const fs::path& p) {
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
}

bool panelOf(const std::string& name, Surface& out) {
    for (const Surface p : kPanels)
        if (name == panelName(p)) {
            out = p;
            return true;
        }
    return false;
}

size_t slot(Surface p) { return static_cast<size_t>(std::find(std::begin(kPanels), std::end(kPanels), p) - std::begin(kPanels)); }

double overlap(const ScreenRect& a, const ScreenRect& b) {
    const double w = std::min(a.x + a.w, b.x + b.w) - std::max(a.x, b.x), h = std::min(a.y + a.h, b.y + b.h) - std::max(a.y, b.y);
    return w > 0 && h > 0 ? w * h : 0;
}

}  // namespace

bool parseNamed(const std::string& text, NamedLayout& n) {
    NamedLayout r;
    if (!parseLayout(text, r.layout)) return false;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream in(line);
        std::string key;
        if (!(in >> key)) continue;
        if (key == "about") {
            std::getline(in >> std::ws, r.about);
        } else if (key == "order") {
            if (!(in >> r.order) || r.order < 0) return false;
        } else if (key == "on") {
            NamedLayout::On o;
            std::string panel;
            if (!(in >> panel >> o.monitor >> o.x >> o.y >> o.w >> o.h) || !panelOf(panel, o.panel)) return false;
            if (o.monitor < 1 || o.monitor > 16 || !(o.x >= 0 && o.y >= 0 && o.w >= 5 && o.h >= 5 && o.x + o.w <= 100.5 && o.y + o.h <= 100.5)) return false;
            r.on.push_back(o);
        }
    }
    r.name = n.name;
    r.path = n.path;
    n = r;
    return true;
}

std::string formatNamed(const NamedLayout& n) {
    SavedLayout l = n.layout;   // the windows' places are the "on" lines
    l.main = {};
    l.maximized = false;
    for (SavedLayout::Place& p : l.places) p = {};
    std::string text = formatLayout(l);
    if (const size_t at = text.find("main "); at != std::string::npos) text.erase(at, text.find('\n', at) + 1 - at);
    std::ostringstream out;
    out << text;
    if (!n.about.empty()) out << "about " << n.about << "\n";
    if (n.order > 0) out << "order " << n.order << "\n";
    const auto part = [](double v) { return std::round(v * 100) / 100; };
    for (const NamedLayout::On& o : n.on)
        out << "on " << panelName(o.panel) << " " << o.monitor << " " << part(o.x) << " " << part(o.y) << " " << part(o.w) << " " << part(o.h) << "\n";
    return out.str();
}

void readLayouts(const std::string& folder, std::vector<NamedLayout>& list, std::vector<std::string>& warnings) {
    std::error_code ec;
    for (fs::directory_iterator it(fs::path(std::u8string(folder.begin(), folder.end())), ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".ini") continue;
        std::ifstream in(it->path(), std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        NamedLayout n;
        n.name = utf8(it->path().stem());
        n.path = utf8(it->path());
        if (!parseNamed(text.str(), n)) {
            warnings.push_back("The layout " + n.path + " cannot be read");
            continue;
        }
        const auto same = std::find_if(list.begin(), list.end(), [&](const NamedLayout& o) { return o.name == n.name; });
        if (same != list.end()) *same = n;
        else list.push_back(n);
    }
    std::sort(list.begin(), list.end(), [](const NamedLayout& a, const NamedLayout& b) {
        if (a.own() != b.own()) return b.own();
        return a.order != b.order ? a.order < b.order : a.name < b.name;
    });
}

SavedLayout placedOn(const NamedLayout& n, const std::vector<ScreenRect>& monitors, int& missing) {
    SavedLayout l = n.layout;
    missing = 0;
    for (const Surface p : kPanels) {
        PanelPlace& pl = l.docks.of(p);
        if (pl.side != Dock::Float) continue;
        const auto o = std::find_if(n.on.begin(), n.on.end(), [&](const NamedLayout::On& x) { return x.panel == p; });
        if (o == n.on.end() || o->monitor > static_cast<int>(monitors.size())) {
            pl.side = pl.home;
            if (l.docks.present(p)) ++missing;
            continue;
        }
        const ScreenRect& m = monitors[static_cast<size_t>(o->monitor - 1)];
        const auto at = [](int from, int size, double percent) { return from + static_cast<int>(std::lround(size * std::min(percent, 100.0) / 100)); };
        const int x0 = at(m.x, m.w, o->x), y0 = at(m.y, m.h, o->y);
        l.places[slot(p)] = {x0, y0, at(m.x, m.w, o->x + o->w) - x0, at(m.y, m.h, o->y + o->h) - y0};
    }
    return l;
}

NamedLayout::On placeAsOn(Surface panel, const ScreenRect& window, const std::vector<ScreenRect>& monitors) {
    NamedLayout::On o;
    o.panel = panel;
    if (monitors.empty()) return o;
    size_t best = 0;
    for (size_t k = 1; k < monitors.size(); ++k)
        if (overlap(window, monitors[k]) > overlap(window, monitors[best])) best = k;
    const ScreenRect& m = monitors[best];
    o.monitor = static_cast<int>(best) + 1;
    // What hangs over the monitor's edge comes back onto it.
    const auto part = [](int from, int size, int all, double& at, double& of) {
        of = std::clamp(100.0 * size / std::max(all, 1), 5.0, 100.0);
        at = std::clamp(100.0 * from / std::max(all, 1), 0.0, 100.0 - of);
    };
    part(window.x - m.x, window.w, m.w, o.x, o.w);
    part(window.y - m.y, window.h, m.h, o.y, o.h);
    return o;
}

std::string layoutNameError(const std::string& name, const std::vector<NamedLayout>& list) {
    if (name.size() > 40 || name.find_first_of("\\/:*?\"<>|.&\t") != std::string::npos) return "A layout's name cannot have \\ / : * ? \" < > | . or & in it, nor be longer than 40 letters";
    for (const NamedLayout& n : list)
        if (n.name == name && !n.own()) return name + " comes with Melange: choose another name";
    return {};
}

}  // namespace ohm
