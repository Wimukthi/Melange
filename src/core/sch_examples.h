// src/core/sch_examples.h - internal: the example builders shared between the example files.
#pragma once
#include <vector>
#include "schematic.h"

namespace ohm::detail {

void addBasicExamples(std::vector<Example>& out);
void addAmplifierExamples(std::vector<Example>& out);

}  // namespace ohm::detail