// The LED is on while a button is pressed. The button goes from the pin to ground.
const int button = $BUTTON;
const int led = $LED;

void setup() {
  pinMode(button, INPUT_PULLUP);   // high until the button pulls it low
  pinMode(led, OUTPUT);
}

void loop() {
  if (digitalRead(button) == LOW) {
    digitalWrite(led, HIGH);
  } else {
    digitalWrite(led, LOW);
  }
}
