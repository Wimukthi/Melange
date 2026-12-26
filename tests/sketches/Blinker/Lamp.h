#ifndef LAMP_H
#define LAMP_H
#include <Arduino.h>
#include "config.h"
class Lamp {
public:
  Lamp(int pin);
  void flip();
  bool lit() const { return lit_; }
private:
  int pin_;
  bool lit_ = false;
};
#endif
