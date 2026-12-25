// Makes a sine: a table of its values sets the PWM. A resistor and a capacitor after the pin smooth it.
const int out = $PWM;
unsigned char wave[32];

void setup() {
  pinMode(out, OUTPUT);
  analogWriteFrequency(31250);               // fast PWM is easy to smooth
  for (int i = 0; i < 32; i++) {
    wave[i] = 128 + 100 * sin(2 * PI * i / 32);
  }
}

void loop() {
  for (int i = 0; i < 32; i++) {
    analogWrite(out, wave[i]);
    delayMicroseconds(100);
  }
}
