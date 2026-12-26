#include "config.h"
#include "Lamp.h"
Lamp lamp(kPin);
void setup() { Serial.begin(9600); }
void loop() { lamp.flip(); report(lamp.lit()); delay(kWait); }
