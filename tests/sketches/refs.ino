struct Reading { float volts; int raw; };
enum class Mode : uint8_t { Idle, Run };
Mode mode = Mode::Idle;
void measure(int pin, Reading &r, int times = 4) { long sum = 0; for (int i = 0; i < times; i++) sum += analogRead(pin); r.raw = sum / times; r.volts = r.raw * 5.0 / 1023.0; }
void swap(int &a, int &b) { int t = a; a = b; b = t; }
void setup() { Serial.begin(115200); }
void loop() { Reading r; measure(A0, r); int a = 1, b = 2; swap(a, b); if (mode == Mode::Idle && r.volts > 1.0f) mode = Mode::Run; Serial.println(r.volts, 2); for (auto i = 0; i < 3; ++i) delay(1); }
