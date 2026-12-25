// A knob on an analog input sets how bright an LED is.
const int knob = $ANALOG;
const int led = $PWM;

void setup() {
  pinMode(led, OUTPUT);
}

void loop() {
  int value = analogRead(knob);                    // 0 to 1023
  analogWrite(led, map(value, 0, 1023, 0, 255));   // 0 to 255
  delay(1);
}
