// A servo opens a small door for two seconds when the button is pressed, and tells how often.
#include <Servo.h>

class Door {
  Servo servo;
  int count = 0;
public:
  void attach(int pin) {
    servo.attach(pin);
    servo.write(0);
  }
  void open() {
    count++;
    servo.write(90);
    Serial.println(String("Open, number ") + count);
  }
  void close() { servo.write(0); }
};

const int button = 2;
Door door;

void setup() {
  Serial.begin(9600);
  pinMode(button, INPUT_PULLUP);
  door.attach(9);
}

void loop() {
  if (digitalRead(button) == LOW) {
    door.open();
    delay(2000);
    door.close();
  }
}
