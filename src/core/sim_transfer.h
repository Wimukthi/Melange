// src/core/sim_transfer.h - a transfer function H(s) as a person or LTspice writes it: "1/(1+s*1m)", "exp(-s*1u)*1k/s",
// turned into a ratio of two polynomials in s and a delay.  Internal to the simulator core.
//
//   numbers with SPICE suffixes   s   pi   + - * / ^ ** (whole powers of s)   exp(-s*T): a delay of T
//   sqrt exp ln log log10 sin cos tan atan abs of numbers
#pragma once
#include <complex>
#include <string>
#include <vector>

namespace ohm::sim {

/// exp(-s delay) (num[0] + num[1] s + ...) / (den[0] + den[1] s + ...); den's last coefficient is not 0, num's degree is not
/// above den's and both have no common factor s.
struct Transfer {
    std::vector<double> num{ 1.0 }, den{ 1.0 };
    double delay = 0;
    std::complex<double> at(std::complex<double> s) const;
};

/// Throws CircuitError, "the transfer function ...", for text that is not such a function.
Transfer parseTransfer(const std::string& text);

}  // namespace ohm::sim
