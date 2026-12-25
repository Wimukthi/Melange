// Blinks by looking at the clock, so that the program is free to do other things meanwhile.
const int led = $LED;
const int button = $BUTTON;
const unsigned long half = 50;      // milliseconds on, and off

unsigned long changed = 0;
bool lit = false;

void setup() {
  pinMode(led, OUTPUT);
  pinMode(button, INPUT_PULLUP);
}

void loop() {
  unsigned long pause = digitalRead(button) == LOW ? half / 4 : half;   // faster while pressed
  if (millis() - changed >= pause) {
    changed = millis();
    lit = !lit;
    digitalWrite(led, lit);
  }
}
