// Three LEDs as a traffic light: a table of steps instead of a long list of commands.
const int red = $OUT;
const int yellow = $OUT2;
const int green = $OUT3;

struct Step {
  bool red, yellow, green;
  int time;                  // milliseconds
};

const struct Step steps[] = {
  { 1, 0, 0, 100 },
  { 1, 1, 0, 30 },
  { 0, 0, 1, 100 },
  { 0, 1, 0, 30 },
};

int now = 0;

void setup() {
  pinMode(red, OUTPUT);
  pinMode(yellow, OUTPUT);
  pinMode(green, OUTPUT);
}

void loop() {
  digitalWrite(red, steps[now].red);
  digitalWrite(yellow, steps[now].yellow);
  digitalWrite(green, steps[now].green);
  delay(steps[now].time);
  now = (now + 1) % 4;
}
