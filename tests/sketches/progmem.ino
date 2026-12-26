#include <avr/pgmspace.h>
const uint8_t digits[] PROGMEM = { B00111111, B00000110, 0b01011011 };
const char msg[] PROGMEM = "hi";
const byte segPins[7] = { 2, 3, 4, 5, 6, 7, 8 };
void show(byte n) { byte v = pgm_read_byte(&digits[n]); for (byte i = 0; i < 7; i++) digitalWrite(segPins[i], bitRead(v, i)); }
void setup() { for (byte p : segPins) pinMode(p, OUTPUT); Serial.begin(9600); Serial.println(msg[0]); }
void loop() { static byte n = 0; show(n); n = (n + 1) % 3; delay(500); }
