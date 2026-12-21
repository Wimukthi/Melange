// src/core/sim_transfer.cpp - the reader of transfer functions, sim_transfer.h.
#include "sim_transfer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>

#include "circuit.h"
#include "sim_spice.h"

namespace ohm::sim {
namespace {

using Poly = std::vector<double>;   // by power of s; never empty, its last coefficient not 0 unless it is the only one
constexpr size_t kMost = 20;        // the highest power of s

[[noreturn]] void refuse(const std::string& what) { throw CircuitError("the transfer function " + what); }

void trim(Poly& p) {
    while (p.size() > 1 && p.back() == 0) p.pop_back();
    if (p.size() > kMost + 1) refuse("has a power of s above " + std::to_string(kMost));
}
bool zero(const Poly& p) { return p.size() == 1 && p[0] == 0; }
Poly times(const Poly& a, const Poly& b) {
    Poly r(a.size() + b.size() - 1, 0.0);
    for (size_t i = 0; i < a.size(); ++i)
        for (size_t j = 0; j < b.size(); ++j) r[i + j] += a[i] * b[j];
    trim(r);
    return r;
}
Poly plus(const Poly& a, const Poly& b, double sign) {
    Poly r(std::max(a.size(), b.size()), 0.0);
    for (size_t i = 0; i < a.size(); ++i) r[i] += a[i];
    for (size_t i = 0; i < b.size(); ++i) r[i] += sign * b[i];
    trim(r);
    return r;
}

/// Recursive descent over ratios of polynomials with a delay.
class Reader {
public:
    explicit Reader(const std::string& text) : s_(text) {}

    Transfer run() {
        if (s_.size() > 10000) refuse("is longer than 10,000 characters");
        skip();
        if (p_ >= s_.size()) refuse("is empty");
        Transfer t = sum();
        skip();
        if (p_ < s_.size()) fail(std::string("'") + s_[p_] + "' is not expected");
        while (t.num.size() > 1 && t.den.size() > 1 && t.num[0] == 0 && t.den[0] == 0) t.num.erase(t.num.begin()), t.den.erase(t.den.begin());
        if (zero(t.num)) t.den = { 1.0 }, t.delay = 0;
        if (std::fabs(t.delay) < 1e-24) t.delay = 0;
        if (t.delay < 0) refuse("looks into the future: a delay is written exp(-s*T)");
        if (t.num.size() > t.den.size())
            refuse("has a higher power of s above the line than below it, a gain without end at high frequencies: divide it by something like (1+s*1n)");
        for (const Poly* p : { &t.num, &t.den })
            for (double c : *p)
                if (!std::isfinite(c)) refuse("has a number that is too large");
        return t;
    }

private:
    const std::string& s_;
    size_t p_ = 0;
    int depth_ = 0;

    [[noreturn]] void fail(const std::string& what) const { refuse(what + " at character " + std::to_string(p_ + 1)); }
    void skip() { while (p_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[p_]))) ++p_; }
    bool eat(char c) {
        skip();
        if (p_ >= s_.size() || s_[p_] != c) return false;
        ++p_;
        return true;
    }
    static bool constant(const Transfer& t) { return t.num.size() == 1 && t.den.size() == 1 && t.delay == 0; }
    static Transfer number(double v) { return { { v }, { 1.0 }, 0.0 }; }

    Transfer sum() {
        if (++depth_ > 100) fail("is nested too deeply");
        Transfer a = product();
        for (;;) {
            const bool add = eat('+');
            if (!add && !eat('-')) break;
            const Transfer b = product();
            const double sign = add ? 1.0 : -1.0;
            if (zero(b.num)) continue;
            if (zero(a.num)) {
                a = b;
                for (double& c : a.num) c *= sign;
                continue;
            }
            if (std::fabs(a.delay - b.delay) > 1e-12 * std::max(std::fabs(a.delay), std::fabs(b.delay)))
                fail("adds terms with different delays, which Melange cannot do,");
            if (a.den == b.den) {
                a.num = plus(a.num, b.num, sign);
            } else {
                a.num = plus(times(a.num, b.den), times(b.num, a.den), sign);
                a.den = times(a.den, b.den);
            }
        }
        --depth_;
        return a;
    }
    Transfer product() {
        Transfer a = unary();
        for (;;) {
            skip();
            if (s_.compare(p_, 2, "**") == 0) break;
            if (eat('*')) {
                const Transfer b = unary();
                a = { times(a.num, b.num), times(a.den, b.den), a.delay + b.delay };
            } else if (eat('/')) {
                const Transfer b = unary();
                if (zero(b.num)) fail("divides by 0");
                a = { times(a.num, b.den), times(a.den, b.num), a.delay - b.delay };
            } else {
                break;
            }
        }
        return a;
    }
    Transfer unary() {
        if (eat('-')) {
            Transfer t = unary();
            for (double& c : t.num) c = -c;
            return t;
        }
        if (eat('+')) return unary();
        const Transfer base = primary();
        skip();
        const bool power = s_.compare(p_, 2, "**") == 0;
        if (!power && !(p_ < s_.size() && s_[p_] == '^')) return base;
        p_ += power ? 2 : 1;
        const Transfer e = unary();
        if (!constant(e)) fail("has a power that is not a number");
        const double n = e.num[0] / e.den[0];
        if (constant(base)) return number(std::pow(base.num[0] / base.den[0], n));
        if (n != std::floor(n) || std::fabs(n) > static_cast<double>(kMost)) fail("has a power of s that is not a whole number up to 20");
        Transfer r = number(1);
        for (int k = 0; k < static_cast<int>(std::fabs(n)); ++k) r = { times(r.num, base.num), times(r.den, base.den), r.delay + base.delay };
        if (n < 0) {
            if (zero(r.num)) fail("divides by 0");
            std::swap(r.num, r.den);
            r.delay = -r.delay;
        }
        return r;
    }
    Transfer primary() {
        if (eat('(')) {
            const Transfer t = sum();
            if (!eat(')')) fail("needs ')'");
            return t;
        }
        skip();
        const size_t from = p_;
        if (p_ >= s_.size()) fail("ends too early");
        if (std::isdigit(static_cast<unsigned char>(s_[p_])) || s_[p_] == '.') {
            while (p_ < s_.size() && (std::isdigit(static_cast<unsigned char>(s_[p_])) || s_[p_] == '.')) ++p_;
            if (p_ + 1 < s_.size() && (s_[p_] == 'e' || s_[p_] == 'E')) {
                const size_t q = p_ + (s_[p_ + 1] == '+' || s_[p_ + 1] == '-' ? 2 : 1);
                if (q < s_.size() && std::isdigit(static_cast<unsigned char>(s_[q])))
                    for (p_ = q; p_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[p_]));) ++p_;
            }
            while (p_ < s_.size() && std::isalpha(static_cast<unsigned char>(s_[p_]))) ++p_;
            double v = 0;
            if (!spiceNumber(s_.substr(from, p_ - from), v)) fail(s_.substr(from, p_ - from) + " is not a number");
            return number(v);
        }
        std::string name;
        while (p_ < s_.size() && (std::isalnum(static_cast<unsigned char>(s_[p_])) || s_[p_] == '_')) name += static_cast<char>(std::tolower(static_cast<unsigned char>(s_[p_++])));
        if (name == "s") return { { 0.0, 1.0 }, { 1.0 }, 0.0 };
        if (name == "pi") return number(std::numbers::pi);
        if (name.empty()) fail(std::string("'") + s_[p_] + "' is not expected");
        if (!eat('(')) refuse("knows no " + name + ": it is made of numbers and s");
        const Transfer x = sum();
        if (!eat(')')) fail("needs ')'");
        if (name == "exp" && !constant(x)) {   // exp(a - s T): a delay
            if (x.den.size() != 1 || x.num.size() != 2 || x.delay != 0) fail("has an exp() that is not a delay, exp(-s*T),");
            return { { std::exp(x.num[0] / x.den[0]) }, { 1.0 }, -x.num[1] / x.den[0] };
        }
        static const struct { const char* name; double (*f)(double); } kKnown[] = {
            { "sqrt", std::sqrt }, { "exp", std::exp }, { "ln", std::log }, { "log", std::log }, { "log10", std::log10 }, { "sin", std::sin },
            { "cos", std::cos }, { "tan", std::tan }, { "atan", std::atan }, { "abs", std::fabs } };
        for (const auto& k : kKnown) {
            if (name != k.name) continue;
            if (!constant(x)) refuse("has " + name + "() of s; Melange takes ratios of powers of s and delays exp(-s*T)");
            return number(k.f(x.num[0] / x.den[0]));
        }
        refuse("knows no " + name + "()");
    }
};

}  // namespace

std::complex<double> Transfer::at(std::complex<double> s) const {
    // Scaled by a power of |s| where that is large, so that no power of it overflows.
    std::complex<double> n = 0, d = 0;
    if (std::abs(s) <= 1) {
        for (size_t k = num.size(); k-- > 0;) n = n * s + num[k];
        for (size_t k = den.size(); k-- > 0;) d = d * s + den[k];
    } else {
        const std::complex<double> z = 1.0 / s;
        for (size_t k = 0; k < den.size(); ++k) {
            n = n * z + (k < num.size() ? num[k] : 0.0);
            d = d * z + den[k];
        }
    }
    return n / d * std::exp(-s * delay);
}

Transfer parseTransfer(const std::string& text) { return Reader(text).run(); }

}  // namespace ohm::sim
