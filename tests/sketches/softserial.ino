#include <SoftwareSerial.h>
SoftwareSerial mySerial(10, 11);
void setup() { mySerial.begin(4800); mySerial.println("Hello"); }
void loop() { if (mySerial.available()) Serial.write(mySerial.read()); }
