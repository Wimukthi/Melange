// Each press of a button turns the LED over. The button goes from the pin to ground.
const int button = $BUTTON;
const int led = $LED;

bool lamp = false;
int last = HIGH;

void setup() {
  pinMode(button, INPUT_PULLUP);
  pinMode(led, OUTPUT);
}

void loop() {
  int now = digitalRead(button);
  if (now == LOW && last == HIGH) {   // just now pressed
    lamp = !lamp;
    digitalWrite(led, lamp);
    delay(10);                        // a real button bounces: let it settle
  }
  last = now;
}
