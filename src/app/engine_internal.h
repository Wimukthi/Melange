// src/app/engine_internal.h - Engine::Impl, shared by the engine files.  Own header.
#pragma once
#include <algorithm>
#include <chrono>
#include <functional>
#include <atomic>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <string>
#include <vector>
#include "engine.h"
#include "engine_workers.h"

namespace ohm {

/// About 2000 slices per screen, twenty screens of memory, allocated once per run.
inline constexpr int kSlicesPerScreen = 2000;
inline constexpr int kMemoryScreens = 20;
inline constexpr int kRingSize = kMemoryScreens * kSlicesPerScreen;

/// One slice of one probe: the lowest and highest voltage in its time span.
struct EngineSlice {
    double t = 0, lo = 0, hi = 0;
};

struct Engine::Impl {
    Netlist net;
    Netlist view;                           // net as the sheet shown sees it
    std::string prefix;
    std::unique_ptr<Simulator> sim;
    std::vector<Component> components;       // the running components, for update()
    std::map<std::string, int> compIndex;    // id -> index in components
    ScopeTrigger trig;                       // the scope's trigger
    std::vector<RealKind> realKinds;         // Real mode: the circuit's kinds (update() changes a real part's own parts too)
    static void updateOne(Impl& I, const Component& changed);   // one running component's new values

    struct Probe {
        std::string id;
        const std::string* node = nullptr;   // prepared in restart(), read in the step loop
        bool ground = false;
        std::string part;                    // a current probe: the part whose current it records
        std::vector<EngineSlice> ring;       // kRingSize slices, allocated once
        int head = 0, count = 0;
        double curLo = 0, curHi = 0;
        double last = 0;                     // the newest sample: what an empty slice shows
        bool curValid = false;
        int handle = kUnresolved;            // the simulator's handle of the node or part, found at the first sample
        bool missing = false;                // the part is not there: it reads 0
    };
    static constexpr int kUnresolved = -1000;
    std::vector<Probe> probes;

    /// Real mode's tolerance ghosts (engine_ghosts.cpp): the circuit again with each R, C and L value somewhere in its
    /// tolerance, stepped with the main one; its probes fill rings of their own.  A ghost that fails is dropped (sim null).
    struct Ghost {
        std::unique_ptr<Simulator> sim;
        std::vector<Probe> probes;
        std::map<std::string, double> factor;   // id -> its value's factor
        double sliceT = 0;                       // the start of its slice being filled (as curSliceT, while it runs alone)
    };
    std::vector<Ghost> ghosts;
    /// The ghosts step on these threads, each on its own, beside the main run: a chunk of steps at a time.
    std::unique_ptr<Workers> workers;
    /// Self-heating's temperatures for the ghosts, given to them between chunks, when no thread steps them.
    std::vector<std::pair<std::string, double>> ghostTemps;
    double stepCost = 1e-6;                      // seconds per step of the main run and its ghosts, for the chunk size

    /// Threaded (Engine::setThreaded): everything above belongs to whoever holds `mtx`.  The window counts itself in
    /// `want` while it waits for it, and the run gives way within 16 steps (a chunk with ghosts).
    mutable std::recursive_mutex mtx;
    mutable std::atomic<int> want{ 0 };
    std::thread worker;
    std::mutex wakeM;
    std::condition_variable wake;
    bool pending = false, quit = false, threaded = false;   // under wakeM (threaded: the GUI's own)
    std::atomic<bool> stopping{ false };         // setThreaded(false): the thread ends its chunks at once
    void workLoop();                             // engine.cpp: the thread's loop
    void makeGhosts(const Schematic& s);         // restart: kGhosts ghosts when s.real and s.ghosts
    void updateGhosts(const Component& changed); // a value changed: the ghosts follow, with their factors

    /// Real mode: a part with a rating, watched at every slice (engine_stress.cpp).
    struct Rated {
        PartStress s;                        // s.id: the simulator's id
        char kind = 'R';                     // R C L V D Q (BJT) M (MOSFET)
        std::vector<std::string> nodes;      // its pins' nodes
        double ratingP = 0, ratingI = 0, ratingV = 0;
        double avgP = 0, avgI = 0, peakV = 0, peakI = 0;
        double over = 0;                     // how long it has been at its burning point
        bool noted = false;                  // its going over the rating is reported once
        double rth = 0, tau = 0, tmax = 0;   // self-heating: degC per W, thermal time constant (s), the hottest it survives
        double tempSet = 0;                  // the temperature the simulator was last given
        Component original;                  // as it was before it burnt
    };
    std::vector<Rated> rated;
    std::vector<PartStress> events;          // since takeStressEvents()
    /// The diodes, whose average current an LED's light follows (engine_light.cpp).
    struct Light {
        std::string id;                      // the simulator's
        int handle = 0;
        double sum = 0, average = 0;         // over the steps of the slice being filled; as averageCurrent gives it
    };
    std::vector<Light> lights;
    int lightSteps = 0;                      // steps in the slice being filled
    void findLights();                       // restart
    void shine() {                           // after each step
        if (lights.empty()) return;
        ++lightSteps;
        for (Light& l : lights) l.sum += sim->currentAt(l.handle);
    }
    void averageLights();                    // one slice

    void rateParts();                        // builds `rated` from the components and the real kinds (restart)
    void rate();                             // one slice: the loads, burning what lasted too long
    void heat(Rated& r, double power);       // one slice of a part's self-heating

    /// One probe's ring as a time-ordered sequence.
    struct Ring {
        const Probe& pr;
        int size() const { return pr.count; }
        const EngineSlice& operator[](int i) const { return pr.ring[static_cast<size_t>((pr.head + i) % kRingSize)]; }
        int lower(double t) const {   ///< the first slice at or after t
            int lo = 0, hi = pr.count;
            while (lo < hi) {
                const int m = (lo + hi) / 2;
                if ((*this)[m].t < t) lo = m + 1;
                else hi = m;
            }
            return lo;
        }
    };
    static double screenStart(const Impl& I, ScopeState* state);                          ///< where scope()'s screen starts (engine_scope.cpp)
    static ScopeCapture captureOf(const Impl& I, double from, double to, double t0);      ///< [from, to) of every probe

    double spDiv = 1e-3, dt = 0, sliceW = 0;
    double curSliceT = 0;                    // start of the slice being filled
    double owed = 0;                         // simulation time advance() still owes
    SimSpeed speed;                          // engine_speed.cpp
    double pace = 0, rateFrom = -1, rateWall = 0;   // the speed reached, and the measurement under way
    double wantedRate() const;
    double owedFor(double wall) const;       ///< circuit time for that much real time
    void measureRate(double wall);
    void forgetRate() { pace = 0, rateFrom = -1, rateWall = 0; }
    bool running = false;
    std::string err;
    std::vector<std::string> warns;

    /// A slice is never shorter than a step, or most slices would be empty.
    void setSliceWidth() { sliceW = std::max(spDiv * 10.0 / kSlicesPerScreen, dt); }

    void sample() {
        sampleInto(*sim, probes);
        for (Ghost& g : ghosts)
            if (g.sim) sampleInto(*g.sim, g.probes);
    }

    static void sampleInto(const Simulator& from, std::vector<Probe>& list) {
        for (Probe& pr : list) {
            double v = 0;
            if (pr.handle == kUnresolved && !pr.missing && (!pr.part.empty() || (!pr.ground && pr.node))) {
                try {
                    pr.handle = !pr.part.empty() ? from.partHandle(pr.part) : from.nodeHandle(*pr.node);
                } catch (const CircuitError&) {
                    pr.missing = true;   // a part that is gone: the circuit checks say so
                }
            }
            if (pr.missing || pr.handle == kUnresolved) v = 0;
            else if (!pr.part.empty()) v = from.currentAt(pr.handle);
            else v = from.voltageAt(pr.handle);
            pr.last = v;
            if (!pr.curValid) {
                pr.curLo = pr.curHi = v;
                pr.curValid = true;
            } else {
                pr.curLo = std::min(pr.curLo, v);
                pr.curHi = std::max(pr.curHi, v);
            }
        }
    }

    void pushSlice() {
        pushInto(probes, curSliceT);
        curSliceT += sliceW;
        if (!rated.empty()) rate();
        if (lightSteps > 0) averageLights();
    }

    static void pushInto(std::vector<Probe>& list, double t) {
        for (Probe& pr : list) {
            const EngineSlice s{t, pr.curValid ? pr.curLo : pr.last, pr.curValid ? pr.curHi : pr.last};
            if (pr.count < kRingSize) {
                pr.ring[static_cast<size_t>((pr.head + pr.count) % kRingSize)] = s;
                ++pr.count;
            } else {
                pr.ring[static_cast<size_t>(pr.head)] = s;
                pr.head = (pr.head + 1) % kRingSize;
            }
            pr.curValid = false;
        }
    }

    /// Close the slices that the simulation time has passed.
    void closeSlices() {
        while (sliceW > 0 && sim->time() >= curSliceT + sliceW) pushSlice();
    }

    /// Run n steps, at most `budget` seconds of computing.  Returns how many steps ran; a CircuitError stops the run
    /// and sets err.  With ghosts, they run the same steps on the workers, in chunks of about a millisecond; the budget
    /// is checked between chunks (without ghosts every 16 steps).
    int runSteps(long long n, double budget) {
        const auto start = std::chrono::steady_clock::now();
        const auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
        long long done = 0;
        bool stop = false;
        while (done < n && !stop) {
            const bool withGhosts = !ghosts.empty();
            const long long chunk = withGhosts ? std::min(n - done, std::clamp<long long>(static_cast<long long>(1e-3 / stepCost), 1, 4096)) : n - done;
            if (withGhosts) startGhosts(chunk);
            const auto t0 = std::chrono::steady_clock::now();
            long long k = 0;
            for (; k < chunk; ++k) {
                try {
                    sim->step();
                } catch (const CircuitError& e) {
                    err = e.what();
                    running = false;
                    stop = true;
                    break;
                }
                sampleInto(*sim, probes);
                shine();
                closeSlices();
                if (!withGhosts && ((done + k) & 15) == 15 && ((budget > 0 && elapsed() > budget) || want.load() > 0)) {
                    ++k;
                    stop = true;
                    break;
                }
            }
            if (withGhosts) {
                finishGhosts();
                if (k > 0) stepCost = std::max(1e-8, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / static_cast<double>(k));
            }
            done += k;
            if ((budget > 0 && elapsed() > budget) || want.load() > 0) stop = true;
        }
        return static_cast<int>(done);
    }
    void startGhosts(long long steps);   // engine_ghosts.cpp: each ghost `steps` steps, on the workers
    void finishGhosts();                 // waits for them, then gives them the temperatures that came meanwhile
    std::function<void(int)> ghostTask;  // the workers' task: ghost i
    long long ghostSteps = 0;
};

}  // namespace ohm