volatile byte state = LOW;
volatile unsigned long pulses;
const byte interruptPin = 2;
void blinkIt() { state = !state; pulses++; }
void setup() {
  pinMode(13, OUTPUT); pinMode(interruptPin, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(interruptPin), blinkIt, CHANGE);
}
void loop() { digitalWrite(13, state); noInterrupts(); unsigned long p = pulses; interrupts(); if (p > 10UL) pulses = 0; }
