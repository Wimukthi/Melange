// Stepper.h - stepper motors on 2 or 4 wires.
#pragma once

class Stepper {
  int turn, wires, at = 0;
  int pin[4];
  unsigned long wait = 1000, last = 0;
  void hold(int k) {
    if (wires == 2) { digitalWrite(pin[0], k == 1 || k == 2); digitalWrite(pin[1], k < 2); }
    else { digitalWrite(pin[0], k == 0 || k == 3); digitalWrite(pin[1], k == 1 || k == 2); digitalWrite(pin[2], k < 2); digitalWrite(pin[3], k > 1); }
  }
public:
  Stepper(int steps, int a, int b) : turn(steps), wires(2) { pin[0] = a; pin[1] = b; pinMode(a, OUTPUT); pinMode(b, OUTPUT); }
  Stepper(int steps, int a, int b, int c, int d) : turn(steps), wires(4) { pin[0] = a; pin[1] = b; pin[2] = c; pin[3] = d; for (int k = 0; k < 4; k++) pinMode(pin[k], OUTPUT); }
  void setSpeed(long turnsPerMinute) { wait = 60000000L / turn / turnsPerMinute; }
  void step(int steps) {
    int left = abs(steps);
    while (left > 0) {
      unsigned long now = micros();
      if (now - last < wait) continue;
      last = now;
      at = steps > 0 ? (at + 1) % turn : (at == 0 ? turn - 1 : at - 1);
      hold(at % 4);
      left--;
    }
  }
};
