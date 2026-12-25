// The first program for every chip: an LED goes on and off.
const int led = $LED;        // the pin the LED is on

void setup() {               // runs once, at the start
  pinMode(led, OUTPUT);
}

void loop() {                // runs again and again
  digitalWrite(led, HIGH);   // on
  delay(50);                 // wait 50 milliseconds
  digitalWrite(led, LOW);    // off
  delay(50);
}
