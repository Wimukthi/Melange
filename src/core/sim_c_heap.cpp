// src/core/sim_c_heap.cpp - the texts of String while a program runs (CState::heap), and what String's functions do.
#include "sim_c_work.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace ohm::sim {

/// Forgets the texts whose address stands nowhere: not in the variables, not among the values being worked out.
void CWork::tidy() {
    std::map<std::int64_t, std::shared_ptr<const std::string>> used;
    const auto seen = [&](std::int64_t a) {   // an address may point into a text
        if (a < kHeap(chip) || s.heap.empty()) return;
        auto it = s.heap.upper_bound(a);
        if (it == s.heap.begin()) return;
        --it;
        if (a <= it->first + static_cast<std::int64_t>(it->second->size())) used.insert(*it);
    };
    for (int k = 0; k < std::min(top + 8, kDeep + 40); ++k) seen(stack[k]);
    const size_t n = static_cast<size_t>(chip.pointerSize == 2 ? 2 : 4);
    for (size_t k = 0; k + n <= s.ram.size(); ++k) {
        std::uint32_t a = 0;
        std::memcpy(&a, s.ram.data() + k, n);
        seen(a);
    }
    s.heap = std::move(used);
    s.heapBytes = 0;
    for (const auto& [a, t] : s.heap) s.heapBytes += static_cast<long>(t->size()) + 1;
}

std::int64_t CWork::keep(const std::string& t) {
    if (t.empty()) return 0;
    const long need = static_cast<long>(t.size()) + 1;
    s.cycles += static_cast<std::int64_t>(chip.call * 4 + 2 * chip.mem * static_cast<double>(need) / chip.word);
    const long room = chip.ram - static_cast<long>(s.ram.size());
    if (s.heapBytes + need > room || s.heap.size() >= s.heapMost) {
        tidy();
        s.heapMost = std::max<size_t>(64, s.heap.size() * 2);
        if (s.heapBytes + need > room) return fail("its RAM is used up: the texts of String need more than there is"), 0;
    }
    const std::int64_t from = kHeap(chip), to = 2 * from;   // the first gap after the last one made, then from the start
    for (std::int64_t a = std::max(s.heapNext, from), round = 0; round < 2; a = from, ++round) {
        for (auto it = s.heap.lower_bound(a); a + need <= to; ++it) {
            if (it != s.heap.end() && a + need > it->first) {
                a = it->first + static_cast<std::int64_t>(it->second->size()) + 1;
                continue;
            }
            s.heap.emplace(a, std::make_shared<const std::string>(t));
            s.heapBytes += need;
            s.heapNext = a + need;
            return a;
        }
    }
    return fail("its RAM is used up: the texts of String need more than there is"), 0;
}

std::int64_t CWork::strings(CLib f, int count, std::int64_t* a) {
    const auto str = [&](int k) { return a[k] == 0 ? std::string() : text(a[k]); };
    const auto lower = [](std::string t) {
        for (char& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return t;
    };
    std::string t;
    if (f != CLib::textOf) t = str(0), s.cycles += static_cast<std::int64_t>(chip.mem * static_cast<double>(t.size()) / chip.word);
    const auto place = [&](std::int64_t k) { return static_cast<size_t>(std::clamp<std::int64_t>(k, 0, static_cast<std::int64_t>(t.size()))); };
    switch (f) {
        case CLib::textOf: {
            const std::string& kinds = code.kinds[static_cast<size_t>(a[count - 1])];
            s.cycles += static_cast<std::int64_t>(chip.div);
            return keep(kinds[0] == 's' ? str(0) : cShown(a[0], kinds[0], kinds.size() > 1, a[1]));
        }
        case CLib::textAdd: return keep(t + str(1));
        case CLib::textCompare: {
            const int c = t.compare(str(1));
            return c < 0 ? -1 : c > 0 ? 1 : 0;
        }
        case CLib::textLength: return static_cast<std::int64_t>(t.size());
        case CLib::textCharAt: return a[1] >= 0 && a[1] < static_cast<std::int64_t>(t.size()) ? static_cast<std::int64_t>(static_cast<signed char>(t[static_cast<size_t>(a[1])])) : 0;
        case CLib::textSetCharAt:
            if (a[1] >= 0 && a[1] < static_cast<std::int64_t>(t.size())) t[static_cast<size_t>(a[1])] = static_cast<char>(a[2]);
            return keep(t);
        case CLib::textSubstring: {
            const size_t from = place(std::min(a[1], a[2])), to = place(std::max(a[1], a[2]));
            return keep(t.substr(from, to - from));
        }
        case CLib::textIndexOf: case CLib::textLastIndexOf: {
            const size_t k = f == CLib::textIndexOf ? t.find(str(1), place(a[2])) : t.rfind(str(1), place(a[2]));
            return k == std::string::npos ? -1 : static_cast<std::int64_t>(k);
        }
        case CLib::textToInt: return cCut(std::strtoll(t.c_str(), nullptr, 10), CType::I32);
        case CLib::textToFloat: {
            const double v = std::strtod(t.c_str(), nullptr);
            a[0] = bits(chip.doubleSize == 4 ? static_cast<double>(static_cast<float>(v)) : v);
            return 0;
        }
        case CLib::textSameLetters: return lower(t) == lower(str(1));
        case CLib::textStarts: return t.rfind(str(1), 0) == 0;
        case CLib::textEnds: {
            const std::string end = str(1);
            return t.size() >= end.size() && t.compare(t.size() - end.size(), end.size(), end) == 0;
        }
        case CLib::textTrim: {
            const auto blank = [](char c) { return c == ' ' || (c >= 9 && c <= 13); };
            while (!t.empty() && blank(t.back())) t.pop_back();
            size_t k = 0;
            while (k < t.size() && blank(t[k])) ++k;
            return keep(t.substr(k));
        }
        case CLib::textUpper:
            for (char& c : t) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return keep(t);
        case CLib::textLower: return keep(lower(t));
        case CLib::textReplace: {
            const std::string what = str(1), with = str(2);
            for (size_t k = 0; !what.empty() && t.size() < 65536 && (k = t.find(what, k)) != std::string::npos; k += with.size()) t.replace(k, what.size(), with);
            return keep(t);
        }
        case CLib::textRemove: return keep(t.erase(place(a[1]), a[2] < 0 ? std::string::npos : static_cast<size_t>(a[2])));
        case CLib::textChars: return a[0] == 0 ? a[1] : a[0];
        case CLib::textCopy: {
            if (a[2] <= 0) return 0;
            t.resize(std::min(t.size(), static_cast<size_t>(a[2] - 1)));
            if (std::uint8_t* const p = memory(a[1], static_cast<int>(t.size()) + 1, true)) std::memcpy(p, t.c_str(), t.size() + 1);
            return static_cast<std::int64_t>(t.size());
        }
        default: return 0;
    }
}

/// A number as Serial.print() and String() write it; `how`: a fraction's digits, a whole number's base.
std::string cShown(std::int64_t v, char kind, bool asked, std::int64_t how) {
    if (kind == 'f') {
        char b[400];
        std::snprintf(b, sizeof b, "%.*f", static_cast<int>(asked ? std::clamp<std::int64_t>(how, 0, 20) : 2), CWork::real(v));
        return b;
    }
    if (kind == 'c' && !asked) return std::string(1, static_cast<char>(v));
    if (!asked || how < 2 || how > 36 || how == 10) return std::to_string(v);
    std::uint64_t u = static_cast<std::uint64_t>(v) & 0xffffffffull;
    std::string t;
    do t.insert(t.begin(), "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[u % static_cast<std::uint64_t>(how)]);
    while ((u /= static_cast<std::uint64_t>(how)) != 0);
    return t;
}

}  // namespace ohm::sim
