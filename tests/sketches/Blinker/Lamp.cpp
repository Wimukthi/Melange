#include "Lamp.h"
Lamp::Lamp(int pin) : pin_(pin) { pinMode(pin_, OUTPUT); }
void Lamp::flip() { lit_ = !lit_; digitalWrite(pin_, lit_); }
