// src/core/sim_types_param.h - helpers that build the ParamDefs of the part type table (sim_types*.cpp).  Internal.
#pragma once
#include <initializer_list>
#include <vector>
#include "circuit.h"

namespace ohm::typedefs {

using Rule = ParamDef::Rule;
using Wheel = ParamDef::Wheel;

inline ParamDef pd(const char* name, const char* label, const char* unit, double def, Rule rule, Wheel wheel) {
    ParamDef p;
    p.name = name;
    p.label = label;
    p.unit = unit;
    p.def = def;
    p.rule = rule;
    p.wheel = wheel;
    return p;
}

inline ParamDef withChoices(ParamDef p, std::initializer_list<const char*> choices) {
    for (const char* c : choices) p.choices.push_back(c);
    return p;
}

/// The parameter is advanced: see ParamDef::advanced.
inline ParamDef adv(ParamDef p) {
    p.advanced = true;
    return p;
}

/// The parameter is shown only while the parameter named `other` has one of `values`.
inline ParamDef onlyWhen(ParamDef p, const char* other, std::initializer_list<int> values) {
    p.onlyIf = other;
    for (int v : values) p.onlyValues.push_back(v);
    return p;
}

/// One entry of the table.
TypeInfo type(const char* name, const char* title, const char* prefix, std::initializer_list<const char*> pins, const char* mainParam,
              std::vector<ParamDef> params);

/// The gates and flip-flops (sim_types_logic.cpp).
std::vector<TypeInfo> logicTypes();

/// The power MOSFETs (sim_types_vdmos.cpp).
std::vector<TypeInfo> vdmosTypes();

/// The parameters of a V or an I (sim_types_source.cpp), with `unit` for its values.
std::vector<ParamDef> sourceParams(const char* unit);
std::vector<ParamDef> voltageSourceParams();

}  // namespace ohm::typedefs
