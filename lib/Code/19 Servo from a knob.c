// A knob on an analog input turns a model servo from 0 to 180 degrees.
#include <Servo.h>

const int knob = $ANALOG;
Servo servo;

void setup() {
  servo.attach($PWM);   // its signal wire
}

void loop() {
  int value = analogRead(knob);               // 0 to 1023
  servo.write(map(value, 0, 1023, 0, 180));   // degrees
  delay(15);
}
