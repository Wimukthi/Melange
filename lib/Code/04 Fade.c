// An LED that gets brighter and darker, by switching it on and off very fast (PWM).
const int led = $PWM;

void setup() {
  pinMode(led, OUTPUT);
}

void loop() {
  for (int level = 0; level < 255; level += 5) {
    analogWrite(led, level);          // 0 is off, 255 is always on
    delay(2);
  }
  for (int level = 255; level > 0; level -= 5) {
    analogWrite(led, level);
    delay(2);
  }
}
