#define LED 9
#define KP 2.0
float setpoint = 100, integral = 0, lastError = 0;
unsigned long lastTime;
float readTemp();
double computePID(double input) {
  unsigned long now = millis(); float dt = (now - lastTime) / 1000.0; lastTime = now;
  float error = setpoint - input; integral += error * dt; integral = constrain(integral, -50, 50);
  float d = dt > 0 ? (error - lastError) / dt : 0; lastError = error;
  return KP * error + 0.5 * integral + 0.1 * d;
}
void setup() { analogReference(DEFAULT); pinMode(LED, OUTPUT); Serial.begin(9600); }
void loop() { float t = readTemp(); int out = constrain((int)computePID(t), 0, 255); analogWrite(LED, out); Serial.print(t); Serial.print('\t'); Serial.print("PWM:"); Serial.println(out); delay(100); }
float readTemp() { int raw = analogRead(A0); float v = raw * (5.0 / 1024.0); return (v - 0.5) * 100; }
