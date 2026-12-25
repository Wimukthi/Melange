// Plays a little tune on a buzzer or a small loudspeaker.
const int buzzer = $OUT;

const int notes[] = { 262, 294, 330, 349, 392, 440, 494, 523 };   // hertz: C D E F G A B C

void setup() {
  pinMode(buzzer, OUTPUT);
}

void loop() {
  for (int i = 0; i < 8; i++) {
    tone(buzzer, notes[i]);
    delay(60);
  }
  noTone(buzzer);
  delay(120);
}
