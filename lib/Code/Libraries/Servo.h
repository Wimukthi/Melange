// Servo.h - pulses for model servos: every 20 ms one of 544 us (0 degrees) to 2400 us (180 degrees).
#pragma once
#define MIN_PULSE_WIDTH 544
#define MAX_PULSE_WIDTH 2400
#define DEFAULT_PULSE_WIDTH 1500
#define REFRESH_INTERVAL 20000

class Servo {
  int pin = -1;
  int least = MIN_PULSE_WIDTH, most = MAX_PULSE_WIDTH;
  int width = DEFAULT_PULSE_WIDTH;
public:
  int attach(int onPin, int shortest = MIN_PULSE_WIDTH, int longest = MAX_PULSE_WIDTH) {
    pin = onPin; least = shortest; most = longest;
    pwmMicros(pin, width, REFRESH_INTERVAL);
    return pin;
  }
  void detach() { if (pin >= 0) pwmMicros(pin, 0, REFRESH_INTERVAL); pin = -1; }
  bool attached() { return pin >= 0; }
  void writeMicroseconds(int microseconds) {
    width = constrain(microseconds, least, most);
    if (pin >= 0) pwmMicros(pin, width, REFRESH_INTERVAL);
  }
  void write(int angle) {   // a number from 544 up is a pulse in microseconds
    if (angle >= MIN_PULSE_WIDTH) writeMicroseconds(angle);
    else writeMicroseconds(map(constrain(angle, 0, 180), 0, 180, least, most));
  }
  int readMicroseconds() { return width; }
  int read() { return map((long) width + 1, least, most, 0, 180); }
};
