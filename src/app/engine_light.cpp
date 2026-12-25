// src/app/engine_light.cpp - the average current of the diodes, which an LED's light follows (led.h says how bright that
// is and in which colour).  Every step counts, so a fast PWM dims an LED by its duty, whatever the time base.
#include <cmath>

#include "engine_internal.h"

namespace ohm {

void Engine::Impl::findLights() {
    for (const Component& c : components) {
        if (c.type != "D" || c.id.find('#') != std::string::npos) continue;   // '#': what a real part adds
        try {
            lights.push_back({ c.id, sim->partHandle(c.id) });
        } catch (const CircuitError&) {   // not in the circuit: no light
        }
    }
}

void Engine::Impl::averageLights() {
    constexpr double eye = 0.025;   // s: the eye does not follow faster changes
    const double keep = std::exp(-sliceW / std::min(eye, spDiv / 3));
    for (Light& l : lights) {
        l.average = l.average * keep + l.sum / lightSteps * (1 - keep);
        l.sum = 0;
    }
    lightSteps = 0;
}

double Engine::averageCurrent(const std::string& part) const {
    const Hold hold(*this);
    for (const Impl::Light& l : p->lights)
        if (l.id == p->prefix + part) return l.average;
    return 0;
}

std::vector<MicroStatus> Engine::micros() const {
    const Hold hold(*this);
    std::vector<MicroStatus> out;
    if (p->sim == nullptr) return out;
    for (MicroStatus& m : p->sim->micros()) {
        if (m.id.rfind(p->prefix, 0) != 0) continue;   // on another sheet
        m.id.erase(0, p->prefix.size());
        out.push_back(std::move(m));
    }
    return out;
}

}  // namespace ohm
