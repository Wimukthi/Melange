#define NOTE_C4 262
#define NOTE_G3 196
int melody[] = { NOTE_C4, NOTE_G3, NOTE_G3, 0 };
int noteDurations[] = { 4, 8, 8, 4 };
void setup() {
  for (int thisNote = 0; thisNote < (int)(sizeof(melody) / sizeof(melody[0])); thisNote++) {
    int noteDuration = 1000 / noteDurations[thisNote];
    tone(8, melody[thisNote], noteDuration);
    delay(noteDuration * 1.30);
    noTone(8);
  }
}
void loop() {}
