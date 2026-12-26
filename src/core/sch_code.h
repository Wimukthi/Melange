// src/core/sch_code.h - C programs to begin with (the folder lib/Code, and one's own in Documents\Melange\Code): each is
// a .c file whose name is its title and whose first line, a comment, says what it does.  $LED, $LED2, $LED3, $BUTTON,
// $PWM, $ANALOG and $OUT in it become pins of the chip it is for, the names a person would write.
#pragma once
#include <string>
#include <vector>
#include "circuit.h"
#include "schematic.h"
#include "sim_c.h"

namespace ohm {

struct CodeSample {
    std::string name;                ///< "Blink"
    std::string about;               ///< its first line without the //
    std::string text;
};
const std::vector<CodeSample>& codeSamples();
/// What the editor says of a word of C, and what completing it puts in, a ^ where the caret goes (words.txt in the folder).
struct CodeWord { std::string name, put, about; };
const std::vector<CodeWord>& codeWords();
/// Reads the .c files of the folders, and as libraries for #include the .h files in them and in their Libraries, in the order of their names; one of the same name takes the place of the one before.
void readCodeSamples(const std::vector<std::string>& folders, std::vector<std::string>& warnings);
/// The program with the pins of this chip in it; "" when the chip lacks a pin it needs.
std::string fittedSample(const CodeSample& s, const sim::CChip& chip);
/// How a program names the chip's pin: "LED_BUILTIN", "A0", "PA5", "13".
std::string codePinName(const sim::CChip& chip, int pin);
/// ... and how analogRead() does: "A0", "PA5", "0"; "" for a pin that cannot.
std::string codeAnalogName(const sim::CChip& chip, int pin);
/// The definition of a part that is a microcontroller, in its document; null for any other part.
const Subcircuit* microOf(const Schematic& doc, const Component& c);
/// What a chip runs when it is placed: the first program that fits it, "" without one.
std::string starterProgram(const Subcircuit& def);

}  // namespace ohm
