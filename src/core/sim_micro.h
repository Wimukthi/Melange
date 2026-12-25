// src/core/sim_micro.h - a microcontroller in the circuit: a chip (sim_c.h) whose C program runs as part of the digital
// events (sim_digital.h).  Every pin both drives its net, through its output or pull-up resistance to a supply pin, and
// hears it; the nets are always analog.  Internal to the simulator core.
#pragma once
#include <memory>
#include <string>
#include "sim_c_run.h"
#include "sim_system.h"

namespace ohm::sim {

/// Between the chip's description and the user's program in Component::expr of a part of type Micro.
constexpr char kMicroCut = '\x01';

/// What changes with time: part of LogicState.
struct MicroState {
    struct Pin {
        double up = 0, down = 0;        ///< the conductances to vcc and ground now being gone to ...
        double fromUp = 0, fromDown = 0, since = 0;   ///< ... from these, along a ramp that began at `since`
        bool in = false;                ///< the level the chip hears
    };
    CState c;
    std::vector<Pin> pins;
    bool pending = false;               ///< the pins change at `at` to what c has them do
    double at = 0;
    bool held = true;                   ///< in reset: its supply is too low or its reset pin is active
    std::int64_t sent = 0;              ///< bytes of its serial output that the device has taken
};

/// Micro {its pins in the order of its description, vcc, gnd}.
class MicroDevice final : public Device {
public:
    explicit MicroDevice(Component c);
    void read() override {}
    void setup(Setup& s) override;
    void load(Load& l) override;
    /// What it draws from its supply.
    double current(const Load& l) const override;
    std::complex<double> currentAC(const AcLoad& l, const std::complex<double>* xac) const override;
    MicroDevice* micro() override { return this; }
    bool linear() const override { return true; }

    const CMachine& machine() const { return *machine_; }
    const CChip& chip() const { return machine_->chip(); }
    int count() const { return static_cast<int>(chip().pins.size()); }
    int vcc() const { return pins[pins.size() - 2]; }
    int gnd() const { return pins[pins.size() - 1]; }

    /// Serial output from byte `at` on; what came later before a step was taken back goes.
    void take(std::int64_t at, const std::string& text);
    const std::string& log() const { return log_; }

    static constexpr double kEdge = 5e-9;   ///< the time a pin takes to change
    class Digital* owner = nullptr;
    int index = 0;                          ///< its place in LogicState::micros

private:
    /// Pin k's conductances to vcc and ground at time t.
    void drive(int k, double t, double& up, double& down) const;
    std::unique_ptr<CMachine> machine_;
    std::vector<int> slots_;
    std::string log_;
    std::int64_t logFrom_ = 0;
};

/// The chip of a text, at `clock` Hz (0: its usual one).  Throws CircuitError, also for a clock it is not made for.
CChip microChip(const std::string& text, double clock);
/// The chip's part and the program's part of a Micro's text; the program may be empty.
void cutMicro(const std::string& expr, std::string& chip, std::string& program);
/// What is wrong with a Micro's text, for `pins` pins; empty when nothing is.
std::string checkMicro(const std::string& expr, size_t pins, double clock);

}  // namespace ohm::sim
