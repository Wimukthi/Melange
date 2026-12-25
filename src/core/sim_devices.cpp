// src/core/sim_devices.cpp - makeDevice: the one place that maps a type name to a device class.
#include "sim_devices.h"
#include "sim_dev_delay.h"
#include "sim_dev_vdmos.h"
#include "sim_digital.h"
#include "sim_micro.h"

#include <memory>
#include <string>
#include <utility>

namespace ohm::sim {

std::unique_ptr<Device> makeDevice(const Component& c) {
    const std::string& t = c.type;
    if (t == "R") return std::make_unique<ResistorDevice>(c);
    if (t == "C") return std::make_unique<CapacitorDevice>(c);
    if (t == "L") return std::make_unique<InductorDevice>(c);
    if (t == "V") return std::make_unique<VoltageSourceDevice>(c);
    if (t == "I") return std::make_unique<CurrentSourceDevice>(c);
    if (t == "D") return std::make_unique<DiodeDevice>(c);
    if (t == "NPN" || t == "PNP") return std::make_unique<BjtDevice>(c);
    if (t == "NMOS" || t == "PMOS" || t == "NMOS4" || t == "PMOS4") return std::make_unique<MosDevice>(c);
    if (t == "NVDMOS" || t == "PVDMOS") return std::make_unique<VdmosDevice>(c);
    if (t == "NJFET" || t == "PJFET") return std::make_unique<JfetDevice>(c);
    if (t == "E" || t == "G" || t == "F" || t == "H") return std::make_unique<ControlledDevice>(c);
    if (t == "K") return std::make_unique<CouplingDevice>(c);
    if (t == "B") return std::make_unique<BSourceDevice>(c);
    if (t == "T") return std::make_unique<LineDevice>(c);
    if (t == "Laplace") return std::make_unique<TransferDevice>(c);
    if (t == "OpAmp") return std::make_unique<OpAmpDevice>(c);
    if (t == "Switch") return std::make_unique<SwitchDevice>(c);
    if (t == "Gate" || t == "Inverter" || t == "DFF" || t == "JKFF" || t == "Clock" || t == "PWM" || t == "MCU" || t == "Logic") return std::make_unique<LogicDevice>(c);
    if (t == "Micro") return std::make_unique<MicroDevice>(c);
    throw CircuitError(c.id + ": there is no part type " + t);  // checkComponent has run before
}

}  // namespace ohm::sim