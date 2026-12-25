// src/core/sim_c_texts.cpp - the functions of a C program that work on texts and memory, and Serial (sim_c_built.cpp).
#include "sim_c_work.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ohm::sim {

std::int64_t CWork::texts(CLib f, std::int64_t* a, std::int64_t r) {
    const auto bytes = [&](std::int64_t n) { return static_cast<int>(std::clamp<std::int64_t>(n, 0, 1 << 24)); };
    const auto put = [&](std::int64_t to, const std::string& t, bool end) {
        const int n = static_cast<int>(t.size()) + (end ? 1 : 0);
        s.cycles += static_cast<std::int64_t>(2 * chip.mem * n / chip.word);
        if (n == 0) return;
        if (std::uint8_t* const p = memory(to, n, true)) std::memcpy(p, t.c_str(), static_cast<size_t>(n));
    };
    const auto sign = [](int v) { return static_cast<std::int64_t>(v < 0 ? -1 : v > 0 ? 1 : 0); };
    switch (f) {
        case CLib::strlen: return static_cast<std::int64_t>(text(a[0]).size());
        case CLib::strcpy: put(a[0], text(a[1]), true); return a[0];
        case CLib::strncpy: {
            std::string t = text(a[1]);
            t.resize(static_cast<size_t>(bytes(a[2])), '\0');
            put(a[0], t, false);
            return a[0];
        }
        case CLib::strcat: put(a[0] + static_cast<std::int64_t>(text(a[0]).size()), text(a[1]), true); return a[0];
        case CLib::strcmp: return sign(text(a[0]).compare(text(a[1])));
        case CLib::strncmp: return sign(text(a[0]).substr(0, static_cast<size_t>(bytes(a[2]))).compare(text(a[1]).substr(0, static_cast<size_t>(bytes(a[2])))));
        case CLib::strchr: {
            const std::string t = text(a[0]);
            const size_t k = (a[1] & 255) == 0 ? t.size() : t.find(static_cast<char>(a[1]));
            return k == std::string::npos ? 0 : a[0] + static_cast<std::int64_t>(k);
        }
        case CLib::memcpy: case CLib::memmove: case CLib::memcmp: {
            const int n = bytes(a[2]);
            if (n == 0) return f == CLib::memcmp ? 0 : a[0];
            const std::uint8_t* const from = memory(a[1], n, false);
            std::uint8_t* const to = memory(a[0], n, f != CLib::memcmp);
            s.cycles += static_cast<std::int64_t>(2 * chip.mem * n / chip.word);
            if (from == nullptr || to == nullptr) return 0;
            if (f == CLib::memcmp) return sign(std::memcmp(to, from, static_cast<size_t>(n)));
            std::memmove(to, from, static_cast<size_t>(n));
            return a[0];
        }
        case CLib::memset:
            put(a[0], std::string(static_cast<size_t>(bytes(a[2])), static_cast<char>(a[1])), false);
            return a[0];
        case CLib::atoi: return cCut(std::strtoll(text(a[0]).c_str(), nullptr, 10), chip.intSize == 2 ? CType::I16 : CType::I32);
        case CLib::atof: a[0] = bits(std::strtod(text(a[0]).c_str(), nullptr)); return 0;
        default: return r;
    }
}

std::int64_t CWork::serial(CLib f, int count, std::int64_t* a) {
    const auto number = [&](std::int64_t v, char kind, std::int64_t base) {
        if (kind == 'c') return std::string(1, static_cast<char>(v));
        if (base < 2 || base > 36 || base == 10) return std::to_string(v);
        std::uint64_t u = static_cast<std::uint64_t>(v) & 0xffffffffull;
        std::string t;
        do t.insert(t.begin(), "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[u % static_cast<std::uint64_t>(base)]);
        while ((u /= static_cast<std::uint64_t>(base)) != 0);
        return t;
    };
    switch (f) {
        case CLib::printf: case CLib::sprintf: case CLib::snprintf: {
            const int fixed = f == CLib::printf ? 1 : f == CLib::sprintf ? 2 : 3;
            const std::string& kinds = code.kinds[static_cast<size_t>(a[count - 1])];
            std::vector<std::string> said(kinds.size());
            for (size_t k = 0; k < kinds.size(); ++k)
                if (kinds[k] == 's') said[k] = text(a[fixed + static_cast<int>(k)]);
            std::string t = cFormat(text(a[fixed - 1]), a + fixed, kinds, chip.intSize, said.data());
            s.cycles += static_cast<std::int64_t>(chip.div * 0.5 * static_cast<double>(t.size() + 2));
            if (f == CLib::printf) return send(t), static_cast<std::int64_t>(t.size());
            const std::int64_t whole = static_cast<std::int64_t>(t.size());
            if (f == CLib::snprintf) {
                if (a[1] <= 0) return whole;
                t.resize(std::min(t.size(), static_cast<size_t>(a[1] - 1)));
            }
            if (std::uint8_t* const p = memory(a[0], static_cast<int>(t.size()) + 1, true)) std::memcpy(p, t.c_str(), t.size() + 1);
            return whole;
        }
        case CLib::puts: send(text(a[0]) + "\n"); return 1;
        case CLib::putchar: send(std::string(1, static_cast<char>(a[0]))); return a[0];
        case CLib::serialPrint: case CLib::serialPrintln: {
            const std::string& kinds = code.kinds[static_cast<size_t>(a[count - 1])];
            std::string t;
            if (kinds[0] == 's') {
                t = text(a[0]);
            } else if (kinds[0] == 'f') {
                char b[400];
                std::snprintf(b, sizeof b, "%.*f", static_cast<int>(kinds.size() > 1 ? std::clamp<std::int64_t>(a[1], 0, 20) : 2), real(a[0]));
                t = b;
            } else if (!kinds.empty()) {
                t = number(a[0], kinds[0], kinds.size() > 1 ? a[1] : 10);
            }
            if (f == CLib::serialPrintln) t += "\r\n";
            s.cycles += static_cast<std::int64_t>(chip.div * 0.5 * static_cast<double>(t.size()));
            send(t);
            return static_cast<std::int64_t>(t.size());
        }
        case CLib::serialWrite: {
            const std::string& kinds = code.kinds[static_cast<size_t>(a[count - 1])];
            const std::string t = kinds[0] == 's' && kinds.size() == 1 ? text(a[0]) : std::string();
            if (kinds[0] == 's' && kinds.size() > 1) {   // write(buffer, length)
                const int n = static_cast<int>(std::clamp<std::int64_t>(a[1], 0, 65535));
                const std::uint8_t* const p = n > 0 ? memory(a[0], n, false) : nullptr;
                if (p != nullptr) send(std::string(reinterpret_cast<const char*>(p), static_cast<size_t>(n)));
                return n;
            }
            send(kinds[0] == 's' ? t : std::string(1, static_cast<char>(a[0])));
            return kinds[0] == 's' ? static_cast<std::int64_t>(t.size()) : 1;
        }
        case CLib::serialBegin:
            if (a[0] < 1 || static_cast<double>(a[0]) > chip.clock / 4) return fail("Serial.begin() needs a baud rate the clock can make, such as 9600"), 0;
            s.bit = std::llround(chip.clock / static_cast<double>(a[0]));
            if (chip.tx >= 0) s.pins[static_cast<size_t>(chip.tx)].mode = 1, s.pins[static_cast<size_t>(chip.tx)].latch = true;
            pinsMoved = stop = true;
            return 0;
        case CLib::serialAvailable: return static_cast<std::int64_t>(s.rx.size());
        case CLib::serialRead: case CLib::serialPeek: {
            if (s.rx.empty()) return -1;
            const std::int64_t c = static_cast<unsigned char>(s.rx[0]);
            if (f == CLib::serialRead) s.rx.erase(0, 1);
            return c;
        }
        case CLib::serialFlush:
            if (!s.tx.empty()) s.wait = CState::Wait::Sent, s.waitPin = 1, s.waitEnd = 0, stop = true;
            return 0;
        default: return 0;
    }
}

}  // namespace ohm::sim
