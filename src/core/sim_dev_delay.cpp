// src/core/sim_dev_delay.cpp - the transmission line, the transfer function and the history behind their delays.
#include "sim_dev_delay.h"

#include <algorithm>

namespace ohm::sim {

// -------------------------------------------------------------------------------- the history

void DelayHistory::start(double t, Two values) {
    e_.assign(1, { t, values });
    first_ = 0;
    arrivals_.clear();
    cornerAt_ = -1;
}

void DelayHistory::push(double t, Two values) {
    e_.push_back({ t, values });
    if (cornerAt_ < 0) return;
    const double corner = cornerAt_;
    cornerAt_ = -1;
    const size_t n = e_.size();
    bool bent = n < 4;   // near the start: it may be one
    for (size_t k = 0; k < 2 && !bent; ++k) {
        const auto slope = [&](size_t j) { return (e_[j].v[k] - e_[j - 1].v[k]) / (e_[j].t - e_[j - 1].t); };
        const double after = slope(n - 1), before = slope(n - 2), earlier = slope(n - 3);
        const double bend = (std::fabs(after - before) - 4 * std::fabs(before - earlier)) * cornerStep_;
        bent = bend > 1e-3 * std::fabs(values[k]) + 2e-4;
    }
    if (!bent || arrivals_.size() >= 64) return;
    const double at = corner + delay_;
    const auto next = std::lower_bound(arrivals_.begin(), arrivals_.end(), at);
    const double close = 1e-9 * delay_;
    if ((next != arrivals_.end() && *next - at < close) || (next != arrivals_.begin() && at - *(next - 1) < close)) return;
    arrivals_.insert(next, at);
}

void DelayHistory::rewind(double t) {
    while (e_.size() > first_ + 1 && e_.back().t > t * (1 + 1e-14)) e_.pop_back();
}

void DelayHistory::forget(double t) {
    while (first_ + 3 < e_.size() && e_[first_ + 2].t < t) ++first_;   // one more than the interval, for the parabola
    if (first_ > 1024 && first_ > e_.size() / 2) {
        e_.erase(e_.begin(), e_.begin() + static_cast<std::ptrdiff_t>(first_));
        first_ = 0;
    }
    const auto old = std::lower_bound(arrivals_.begin(), arrivals_.end(), t);   // t is one delay before the present
    arrivals_.erase(arrivals_.begin(), old);
}

double DelayHistory::nextArrival(double t) const {
    const auto it = std::upper_bound(arrivals_.begin(), arrivals_.end(), t * (1 + 1e-12));
    return it == arrivals_.end() ? std::numeric_limits<double>::infinity() : *it;
}

DelayHistory::Two DelayHistory::at(double at) const {
    if (at <= e_[first_].t) return e_[first_].v;
    if (at >= e_.back().t) return e_.back().v;
    const auto it = std::upper_bound(e_.begin() + static_cast<std::ptrdiff_t>(first_), e_.end(), at, [](double t, const Entry& e) { return t < e.t; });
    const size_t k = static_cast<size_t>(it - e_.begin());   // between k - 1 and k
    const Entry &a = e_[k - 1], &b = e_[k];
    Two out;
    for (size_t j = 0; j < 2; ++j) {
        const double slope = (b.v[j] - a.v[j]) / (b.t - a.t);
        out[j] = a.v[j] + slope * (at - a.t);
        if (k < first_ + 2 || k + 1 >= e_.size()) continue;
        const Entry &z = e_[k - 2], &c = e_[k + 1];   // the bend on either side; at a corner one of them is nearly none
        const double left = (slope - (a.v[j] - z.v[j]) / (a.t - z.t)) / (b.t - z.t);
        const double right = ((c.v[j] - b.v[j]) / (c.t - b.t) - slope) / (c.t - a.t);
        if (left * right > 0) out[j] += (std::fabs(left) < std::fabs(right) ? left : right) * (at - a.t) * (at - b.t);
    }
    return out;
}

namespace {

/// What a delayed value is at the time being solved: `known` + `share` of the value being solved.
struct Delayed {
    DelayHistory::Two known{ 0.0, 0.0 };
    double share = 1;   ///< DC: all of it
};
Delayed delayed(const DelayHistory& past, const Pass& p, double delay) {
    Delayed d;
    if (p.mode == Pass::Mode::DC) return d;
    const double from = p.t - delay, last = past.last();
    d.share = from > last && p.t > last ? (from - last) / (p.t - last) : 0.0;
    if (d.share < 1e-9) d.share = 0;
    d.known = d.share > 0 ? past.lastValues() : past.at(from);
    for (double& v : d.known) v *= 1 - d.share;
    return d;
}

}  // namespace

// -------------------------------------------------------------------------------- the line

void LineDevice::read() {
    const double z0 = comp.get("z0"), r = comp.get("r");
    td_ = comp.get("td");
    zs_ = z0 + r / 4;
    zw_ = z0 - r / 4;
    k_ = 2 * z0 / (2 * z0 + r / 2);
    past_.setDelay(td_);
}

void LineDevice::setup(Setup& s) {
    for (int p = 0; p < 2; ++p) {
        const int row = branches[static_cast<size_t>(p)], plus = pins[static_cast<size_t>(2 * p)], minus = pins[static_cast<size_t>(2 * p + 1)];
        in_[p][0] = s.slot(plus, row);
        in_[p][1] = s.slot(minus, row);
        own_[p][0] = s.slot(row, plus);
        own_[p][1] = s.slot(row, minus);
        own_[p][2] = s.slot(row, row);
        for (int q = 0; q < 2; ++q) {
            wave_[p][q][0] = s.slot(row, pins[static_cast<size_t>(2 * q)]);
            wave_[p][q][1] = s.slot(row, pins[static_cast<size_t>(2 * q + 1)]);
            wave_[p][q][2] = s.slot(row, branches[static_cast<size_t>(q)]);
        }
    }
}

DelayHistory::Two LineDevice::waves(const double* x) const {
    DelayHistory::Two w;
    const auto v = [&](size_t pin) { return pins[pin] < 0 ? 0.0 : x[pins[pin]]; };
    for (size_t p = 0; p < 2; ++p) w[p] = v(2 * p) - v(2 * p + 1) + zw_ * x[branches[p]];
    return w;
}

void LineDevice::load(Load& l) {
    const Delayed d = delayed(past_, *l.pass, td_);
    for (int p = 0; p < 2; ++p) {
        l.add(in_[p][0], 1.0);
        l.add(in_[p][1], -1.0);
        l.add(own_[p][0], 1.0);
        l.add(own_[p][1], -1.0);
        l.add(own_[p][2], -zs_);
        l.rhsAdd(branches[static_cast<size_t>(p)], k_ * d.known[static_cast<size_t>(1 - p)] + (1 - k_) * d.known[static_cast<size_t>(p)]);
        if (d.share == 0) continue;
        for (int q = 0; q < 2; ++q) {
            const double w = d.share * (q == p ? 1 - k_ : k_);
            l.add(wave_[p][q][0], -w);
            l.add(wave_[p][q][1], w);
            l.add(wave_[p][q][2], -w * zw_);
        }
    }
}

void LineDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    (void) prev;
    past_.start(0.0, fromOperatingPoint ? waves(x) : DelayHistory::Two{ 0.0, 0.0 });
}

void LineDevice::loadAC(AcLoad& l) const {
    // The exact line, its resistance everywhere: v - Zc i = e^-g (v + Zc i of the other end), in place of the DC rows.
    if (td_ == 0) return;
    const double z0 = comp.get("z0");
    const std::complex<double> root = std::sqrt(std::complex<double>(1.0, -comp.get("r") / (l.omega * td_ * z0)));
    const std::complex<double> zc = z0 * root, e = std::exp(std::complex<double>(0.0, -l.omega * td_) * root);
    for (int p = 0; p < 2; ++p) {
        const int q = 1 - p;
        l.add(wave_[p][p][0], 1 - k_);
        l.add(wave_[p][p][1], k_ - 1);
        l.add(wave_[p][p][2], zs_ + (1 - k_) * zw_ - zc);
        l.add(wave_[p][q][0], k_ - e);
        l.add(wave_[p][q][1], e - k_);
        l.add(wave_[p][q][2], k_ * zw_ - e * zc);
    }
}

std::complex<double> LineDevice::currentAC(const AcLoad&, const std::complex<double>* xac) const { return detail::acV(xac, branches[0]); }

// -------------------------------------------------------------------------------- the transfer function

void TransferDevice::read() {
    gain_ = comp.get("gain");
    if (read_ == comp.expr && !read_.empty()) return;
    h_ = parseTransfer(comp.expr);
    read_ = comp.expr;
    past_.setDelay(h_.delay);
    const size_t n = h_.den.size() - 1;
    const double top = h_.den[n];
    size_t low = 0;
    while (h_.den[low] == 0) ++low;   // the last is not 0
    w0_ = 1;
    if (low < n) w0_ = std::pow(std::fabs(h_.den[low] / top), 1.0 / static_cast<double>(n - low));
    else if (n > 0 && h_.num[0] != 0) w0_ = std::pow(std::fabs(h_.num[0] / top), 1.0 / static_cast<double>(n));
    const auto scaled = [&](const std::vector<double>& p, size_t k) { return k < p.size() ? p[k] / top * std::pow(w0_, static_cast<double>(k) - static_cast<double>(n)) : 0.0; };
    d_ = scaled(h_.num, n);
    a_.resize(n);
    c_.resize(n);
    for (size_t k = 0; k < n; ++k) {
        a_[k] = scaled(h_.den, k);
        c_[k] = scaled(h_.num, k) - d_ * a_[k];
    }
}

void TransferDevice::setup(Setup& s) {
    q_ = s.states(static_cast<int>(2 * a_.size()) + 1);
    if (!branches.empty()) {
        const int br = branches[0];
        s_[0] = s.slot(br, pins[2]); s_[1] = s.slot(br, pins[3]);
        s_[4] = s.slot(pins[0], br); s_[5] = s.slot(pins[1], br);
        s_[6] = s.slot(br, pins[0]); s_[7] = s.slot(br, pins[1]);
    } else {
        s_[0] = s.slot(pins[0], pins[2]); s_[1] = s.slot(pins[0], pins[3]);
        s_[2] = s.slot(pins[1], pins[2]); s_[3] = s.slot(pins[1], pins[3]);
    }
}

/// The output as y times the input.
void TransferDevice::stamp(const auto& l, auto y) const {
    if (!branches.empty()) {
        l.add(s_[0], -y); l.add(s_[1], y);
    } else {
        l.add(s_[0], y); l.add(s_[1], -y);
        l.add(s_[2], -y); l.add(s_[3], y);
    }
}

void TransferDevice::load(Load& l) {
    const Delayed late = h_.delay > 0 ? delayed(past_, *l.pass, h_.delay) : Delayed{};
    const double u = late.known[0] + late.share * (l.v(pins[2]) - l.v(pins[3]));   // what H sees, at the guess
    const size_t n = a_.size();
    double y0 = 0, y1 = d_;   // y = y0 + y1 u
    double* const x = l.now + q_;
    if (l.pass->mode == Pass::Mode::DC) {
        for (size_t k = 0; k < 2 * n; ++k) x[k] = 0;
        if (n > 0) {
            x[0] = u / rest();
            y1 += c_[0] / rest();
        }
    } else if (n > 0) {
        // Each derivative is ag x + h, so every integrator is c + m z, z the last one, and z = z0 + z1 u.
        const double ag = l.ag(), w = w0_ / ag;
        double c = 0, m = 1, sumC = 0, sumM = 0, yc = 0, ym = 0, last = 0;
        for (size_t k = n; k-- > 0;) {
            const int q = q_ + static_cast<int>(2 * k);
            l.now[q] = 0;
            const double h = l.integrate(q) / ag;   // the derivative at x = 0
            if (k + 1 < n) {
                c = w * c - h;
                m *= w;
            } else {
                last = h;
            }
            x[2 * k] = c;
            x[2 * k + 1] = m;
            sumC += a_[k] * c;
            sumM += a_[k] * m;
            yc += c_[k] * c;
            ym += c_[k] * m;
        }
        const double z1 = w / (1 + w * sumM), z0 = -(last + w * sumC) / (1 + w * sumM), z = z0 + z1 * u;
        for (size_t k = 0; k < n; ++k) {
            x[2 * k] += x[2 * k + 1] * z;
            (void) l.integrate(q_ + static_cast<int>(2 * k));   // the derivative, for the next step
        }
        y0 = yc + ym * z0;
        y1 += ym * z1;
    }
    x[2 * n] = u;
    stamp(l, gain_ * y1 * late.share);
    const double fixed = gain_ * (y0 + y1 * late.known[0]);
    if (!branches.empty()) {
        l.add(s_[4], 1.0); l.add(s_[5], -1.0);
        l.add(s_[6], 1.0); l.add(s_[7], -1.0);
        l.rhsAdd(branches[0], fixed);
    } else {
        l.rhsAdd(pins[0], -fixed);
        l.rhsAdd(pins[1], fixed);
    }
}

double TransferDevice::current(const Load& l) const {
    if (!branches.empty()) return l.v(branches[0]);
    double y = d_ * l.now[q_ + static_cast<int>(2 * a_.size())];
    for (size_t k = 0; k < a_.size(); ++k) y += c_[k] * l.now[q_ + static_cast<int>(2 * k)];
    return gain_ * y;
}

void TransferDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    const double u = fromOperatingPoint ? input(x) : 0.0;   // else every integrator starts at 0
    const size_t n = a_.size();
    for (size_t k = 0; k <= 2 * n; ++k) prev[q_ + static_cast<int>(k)] = 0;
    if (n > 0) prev[q_] = u / rest();
    prev[q_ + static_cast<int>(2 * n)] = u;
    past_.start(0.0, { u, 0.0 });
}

void TransferDevice::loadAC(AcLoad& l) const { stamp(l, gain_ * h_.at({ 0.0, l.omega }) - dcGain()); }

std::complex<double> TransferDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    if (!branches.empty()) return detail::acV(xac, branches[0]);
    return gain_ * h_.at({ 0.0, l.omega }) * (detail::acV(xac, pins[2]) - detail::acV(xac, pins[3]));
}

}  // namespace ohm::sim
