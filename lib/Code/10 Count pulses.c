// Counts pulses with an interrupt: count() runs at every rising edge, whatever the program does.
const int input = $BUTTON;

volatile int pulses = 0;     // volatile: it changes behind the program's back

void count() {
  pulses++;
}

void setup() {
  pinMode(input, INPUT);
  Serial.begin(115200);
  attachInterrupt(digitalPinToInterrupt(input), count, RISING);
}

void loop() {
  delay(100);
  noInterrupts();
  int n = pulses;
  pulses = 0;
  interrupts();
  Serial.print(n * 10);
  Serial.println(" Hz");
}
