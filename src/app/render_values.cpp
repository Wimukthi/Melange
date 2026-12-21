// src/app/render_values.cpp - the texts of numbers, units and a part's main value, which every render file uses.
#include "render_internal.h"

#include <cctype>
#include <cmath>
#include <cstring>
#include <string>

namespace ohm {

std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

namespace {

/// The number part of a formatValue result: "1.5k" becomes "1.5 k", "100u" becomes "100 µ".
/// Plain numbers, "inf" and "nan" stay as they are.
std::wstring prettyNumber(const std::string& s) {
    static const char prefixes[] = "fpnumkMGT";
    if (s.size() >= 2 && std::isdigit(static_cast<unsigned char>(s[s.size() - 2])) &&
        std::strchr(prefixes, s[s.size() - 1]) != nullptr) {
        const char p = s[s.size() - 1];
        std::wstring out = wide(s.substr(0, s.size() - 1));
        out += L" ";
        out += p == 'u' ? L'\u00B5' : static_cast<wchar_t>(p);
        return out;
    }
    return wide(s);
}

/// Number and unit: "68 k" + "Ohm" is "68 kΩ", "12" + "V" is "12 V".
std::wstring withUnit(const std::wstring& number, const std::string& unit) {
    if (unit.empty()) return number;
    std::wstring u = unit == "Ohm" ? L"\u03A9" : wide(unit);
    for (size_t at = u.find(L"degC"); at != std::wstring::npos; at = u.find(L"degC")) u.replace(at, 4, L"\u00B0C");
    const bool prefix = number.size() >= 2 && number[number.size() - 2] == L' ';
    return prefix ? number + u : number + L" " + u;
}

}  // namespace

std::wstring prettyField(const Field& f) {
    if (f.key == "id") return wide(f.text);  // a name is not a number
    return withUnit(prettyNumber(f.text), f.unit);
}

std::wstring num(double v, const char* unit) {
    if (unit != nullptr && (std::strncmp(unit, "dB", 2) == 0 || std::strcmp(unit, "\xC2\xB0") == 0) && std::isfinite(v) && std::abs(v) < 1000) {   // never "194 mdB"
        wchar_t b[32];
        swprintf(b, 32, std::abs(v) < 10 ? L"%.3f" : L"%.2f", v);
        std::wstring t = b;
        while (t.back() == L'0') t.pop_back();
        if (t.back() == L'.') t.pop_back();
        return withUnit(t == L"-0" ? L"0" : t, unit);
    }
    return withUnit(prettyNumber(formatValue(v, "")), unit ? unit : "");
}

std::wstring mainValue(const Component& c) {
    const TypeInfo* ti = findType(c.type);
    if (ti == nullptr) return {};
    if (!ti->mainParam.empty()) {
        std::wstring refs;   // F H: "V1 "; K: "L1-L2 "
        for (size_t k = 0; k < c.refs.size(); ++k) refs += (k == 0 ? L"" : L"\u2013") + wide(c.refs[k]);
        if (!refs.empty()) refs += L"  ";
        for (const ParamDef& pd : ti->params)
            if (pd.name == ti->mainParam) return refs + num(c.get(pd.name) * pd.display, pd.unit.c_str());
        return refs;
    }
    if (c.type == "V" || c.type == "I") {
        Wave w;
        try {
            w = c.wave();
        } catch (const CircuitError&) {
            return L"?";   // PWL points that do not read; the simulation says why
        }
        const char* unit = c.type == "V" ? "V" : "A";
        if (w.type == Wave::Type::DC) return num(w.offset, unit);
        if (w.type == Wave::Type::Pulse)
            return num(w.v1, unit) + L"\u2192" + num(w.v2, unit) + (w.per > 0 ? L" " + num(1 / w.per, "Hz") : std::wstring(L" once"));
        if (w.type == Wave::Type::Pwl) return L"PWL " + std::to_wstring(w.points.size()) + L" points" + (w.repeat ? L", repeating" : L"");
        return num(w.amplitude, unit) + L" " + num(w.freq, "Hz");
    }
    if (c.type == "Switch") return c.get("closed") != 0 ? L"closed" : L"open";
    if (c.type == "Gate") return wide(findType("Gate")->params[0].choices[static_cast<size_t>(c.get("kind"))]);
    if (c.type == "X") return wide(c.subckt);   // the name of its definition
    if (!c.model.empty()) return wide(c.model);   // a diode or transistor from the library
    if (c.type == "MCU") {   // the program's first statements
        std::wstring e = wide(c.expr);
        for (wchar_t& ch : e) if (ch == L'\n') ch = L';';
        if (e.empty()) return L"no program";
        return e.size() > 32 ? e.substr(0, 31) + L"…" : e;
    }
    if (c.type == "T") return num(c.get("z0"), "Ohm") + L"  " + num(c.get("td"), "s");
    if (c.type == "Laplace") return c.expr.size() > 32 ? wide(c.expr).substr(0, 31) + L"\u2026" : wide(c.expr);
    if (c.type == "B") {   // the expression, shortened
        const std::wstring e = (c.get("output") != 0 ? L"I = " : L"V = ") + wide(c.expr);
        return e.size() > 32 ? e.substr(0, 31) + L"…" : e;
    }
    return {};  // D, NPN, PNP, NMOS, OpAmp: the id alone is enough
}

}  // namespace ohm
