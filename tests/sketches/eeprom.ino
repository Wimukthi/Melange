#include <EEPROM.h>
void setup() { byte v = EEPROM.read(0); EEPROM.write(0, v + 1); EEPROM.update(1, 5); }
void loop() {}
