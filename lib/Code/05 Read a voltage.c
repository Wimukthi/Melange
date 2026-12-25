// Measures the voltage at a pin and tells it over Serial. Open the Serial tab below to see it.
const int input = $ANALOG;

void setup() {
  Serial.begin(115200);
}

void loop() {
  int value = analogRead(input);
  Serial.print("The pin reads ");
  Serial.println(value);
  delay(20);
}
