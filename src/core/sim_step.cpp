// src/core/sim_step.cpp - step.h: the points of the axes, the circuit of a point, and the runs on the job pool.
#include "step.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include "sim_spice.h"

namespace ohm {

std::string StepAxis::label() const {
    if (kind == Kind::Temp) return "temp";
    if (kind == Kind::Param) return param;
    return part + "." + param;
}

std::vector<double> stepValues(const Sweep& s) { return sweepValues(s); }

std::vector<std::vector<double>> stepPoints(const std::vector<StepAxis>& axes) {
    if (axes.size() > 3) throw CircuitError("At most three axes can be stepped");
    size_t total = 1;
    for (const StepAxis& ax : axes) {
        if (ax.values.empty()) throw CircuitError("The stepped " + ax.label() + " has no values");
        total *= ax.values.size();
        if (total > 100000) throw CircuitError("The steps make more than 100,000 runs");
    }
    std::vector<std::vector<double>> out;
    out.reserve(total);
    std::vector<size_t> idx(axes.size(), 0);
    for (size_t n = 0; n < total; ++n) {
        std::vector<double> at;
        for (size_t k = 0; k < axes.size(); ++k) at.push_back(axes[k].values[idx[k]]);
        out.push_back(std::move(at));
        for (size_t k = axes.size(); k-- > 0;) {   // the last axis moves fastest
            if (++idx[k] < axes[k].values.size()) break;
            idx[k] = 0;
        }
    }
    return out;
}

Circuit stepCircuit(const Circuit& base, const std::vector<StepAxis>& axes, const std::vector<double>& at) {
    Circuit c = base;
    for (size_t k = 0; k < axes.size(); ++k) {
        const StepAxis& ax = axes[k];
        if (ax.kind == StepAxis::Kind::Temp) {
            c.temp = at[k];
        } else if (ax.kind == StepAxis::Kind::Param) {
            throw CircuitError("A .param can only be stepped in a SPICE deck: " + ax.param);
        } else {
            Component* found = nullptr;
            for (Component& comp : c.components)
                if (spiceLower(comp.id) == spiceLower(ax.part)) found = &comp;
            if (found == nullptr) throw CircuitError("There is no part named " + ax.part + " to step");
            (void) found->get(ax.param);   // throws when the type does not have the parameter
            found->set(ax.param, at[k]);
        }
    }
    return c;
}

std::vector<StepResult> runSteps(const CircuitAt& circuitAt, const std::vector<StepAxis>& axes, const Analysis& a,
                                 const std::vector<Measure>& measures, JobPool* pool, const RunControl& control) {
    return runPoints(circuitAt, stepPoints(axes), a, measures, pool, control);
}

std::vector<StepResult> runPoints(const CircuitAt& circuitAt, const std::vector<std::vector<double>>& points, const Analysis& a,
                                  const std::vector<Measure>& measures, JobPool* pool, const RunControl& control) {
    if (points.empty()) return {};
    Analysis an = a;
    if (!an.save.empty())   // the measurements read their signals too
        for (const Measure& m : measures)
            if (m.analysis == a.type)
                for (const std::string& sig : measureSignals(m))
                    if (std::find(an.save.begin(), an.save.end(), sig) == an.save.end()) an.save.push_back(sig);
    auto one = [circuitAt, an, measures](const std::vector<double>& at, const RunControl& rc) {
        StepResult r;
        r.at = at;
        try {
            r.data = run(circuitAt(at), an, rc);
            r.measures = measureAll(measures, r.data);
        } catch (const Cancelled&) {
            throw;
        } catch (const CircuitError& e) {
            r.error = e.what();
        }
        return r;
    };
    std::vector<StepResult> out;
    if (pool == nullptr) {
        std::atomic<double> part{ 0 };
        for (size_t n = 0; n < points.size(); ++n) {
            out.push_back(one(points[n], { control.cancel, &part }));
            if (control.progress != nullptr) *control.progress = static_cast<double>(n + 1) / static_cast<double>(points.size());
        }
        return out;
    }
    std::vector<Job<StepResult>> jobs;
    jobs.reserve(points.size());
    for (const std::vector<double>& at : points)
        jobs.push_back(submit<StepResult>(*pool, [one, at](const RunControl& rc) { return one(at, rc); }));
    for (;;) {
        bool all = true;
        double sum = 0;
        for (const Job<StepResult>& j : jobs) {
            all = all && j.done();
            sum += j.done() ? 1.0 : j.progress();
        }
        if (control.progress != nullptr) *control.progress = sum / static_cast<double>(jobs.size());
        if (control.cancel != nullptr && control.cancel->load()) {
            for (const Job<StepResult>& j : jobs) j.cancel();
            for (const Job<StepResult>& j : jobs) j.wait();
            throw Cancelled();
        }
        if (all) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    for (const Job<StepResult>& j : jobs) {
        if (j.cancelled()) throw Cancelled();
        if (j.ok()) {
            out.push_back(std::move(j.result()));
        } else {   // an exception that was not a CircuitError
            StepResult r;
            r.error = j.error();
            out.push_back(std::move(r));
        }
    }
    for (size_t n = 0; n < out.size(); ++n) out[n].at = points[n];
    return out;
}

std::string stepTable(const std::vector<StepAxis>& axes, const std::vector<StepResult>& runs) {
    std::string out;
    std::vector<std::string> names;
    for (const StepResult& r : runs)
        for (const MeasureResult& m : r.measures)
            if (std::find(names.begin(), names.end(), m.name) == names.end()) names.push_back(m.name);
    for (const StepAxis& ax : axes) out += (out.empty() ? "" : ",") + ax.label();
    for (const std::string& n : names) out += (out.empty() ? "" : ",") + n;
    out += "\n";
    for (const StepResult& r : runs) {
        std::string line;
        for (double v : r.at) line += (line.empty() ? "" : ",") + spiceFmt(v);
        for (const std::string& n : names) {
            std::string cell;
            for (const MeasureResult& m : r.measures)
                if (m.name == n && m.error.empty()) cell = spiceFmt(m.value);
            line += (axes.empty() && line.empty() && &n == &names.front() ? "" : ",") + cell;
        }
        out += line + "\n";
    }
    return out;
}

}  // namespace ohm
