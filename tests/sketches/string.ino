String inputString = "";
bool stringComplete = false;
void setup() { Serial.begin(9600); inputString.reserve(200); }
void loop() {
  while (Serial.available()) { char inChar = (char)Serial.read(); inputString += inChar; if (inChar == '\n') stringComplete = true; }
  if (stringComplete) { Serial.println("got " + inputString); inputString = ""; stringComplete = false; }
  String s = String(analogRead(A0)) + " counts";
  Serial.println(s);
}
