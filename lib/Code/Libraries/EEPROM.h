// EEPROM.h - bytes that stay through a reset of the chip.  They begin at 255 when the simulation starts anew.
#pragma once
#ifndef E2END
#define E2END 1023
#endif

class EEPROMClass {
public:
  uint8_t read(int address) { return eepromRead(address); }
  void write(int address, uint8_t value) { eepromWrite(address, value); }
  void update(int address, uint8_t value) { if (eepromRead(address) != value) eepromWrite(address, value); }
  int length() { return E2END + 1; }
  void begin(int size = 0) { }
  bool commit() { return true; }
};
EEPROMClass EEPROM;
