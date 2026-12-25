// Holds a voltage from a sensor at a wanted value with a PI controller: heaters, motors and supplies do this.
const int sensor = $ANALOG;
const int heater = $PWM;

const float wanted = 600;    // what analogRead() should give
const float kp = 0.8;        // answer to the error now
const float ki = 0.05;       // answer to the error that stays
float sum = 0;

void setup() {
  pinMode(heater, OUTPUT);
}

void loop() {
  float error = wanted - analogRead(sensor);
  sum = constrain(sum + ki * error, 0, 255);
  analogWrite(heater, constrain(kp * error + sum, 0, 255));
  delay(1);
}
