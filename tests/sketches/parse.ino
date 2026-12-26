char buf[32]; int n = 0;
void setup() { Serial.begin(9600); Serial.setTimeout(50); }
void loop() {
  if (Serial.available() > 0) { int v = Serial.parseInt(); analogWrite(9, v); }
  char line[20]; dtostrf(3.14159, 6, 2, line); Serial.println(line);
  sprintf_P(buf, PSTR("%d,%d"), analogRead(A0), highByte(1000)); Serial.write(buf, 3); Serial.write('\n');
}
