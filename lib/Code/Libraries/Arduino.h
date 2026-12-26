// What sketches find in Arduino's core, and Melange's compiler does not have itself.  A program gets only what it uses.
// A function Serial_name(...) is Serial.name(...) in a sketch.
#define DEFAULT 1
#define EXTERNAL 0
#define SERIAL_8N1 0x06

/// Reference: the converters here always measure against the chip's supply.
void analogReference(int mode) { }

unsigned long Serial_patience = 1000;
void Serial_setTimeout(unsigned long milliseconds) { Serial_patience = milliseconds; }
void Serial_end() { }

int Serial_next() {
  unsigned long from = millis();
  while (Serial.available() == 0) if (millis() - from >= Serial_patience) return -1;
  return Serial.read();
}
int Serial_look() {
  unsigned long from = millis();
  while (Serial.available() == 0) if (millis() - from >= Serial_patience) return -1;
  return Serial.peek();
}
String Serial_readString() {
  String text = "";
  int c = Serial_next();
  while (c >= 0) { text += (char) c; c = Serial_next(); }
  return text;
}
String Serial_readStringUntil(char end) {
  String text = "";
  int c = Serial_next();
  while (c >= 0 && c != end) { text += (char) c; c = Serial_next(); }
  return text;
}
int Serial_readBytes(char* to, int most) {
  int n = 0;
  while (n < most) { int c = Serial_next(); if (c < 0) break; to[n++] = c; }
  return n;
}
int Serial_readBytesUntil(char end, char* to, int most) {
  int n = 0;
  while (n < most) { int c = Serial_next(); if (c < 0 || c == end) break; to[n++] = c; }
  return n;
}
bool Serial_find(const char* what) {
  int k = 0;
  while (what[k] != 0) { int c = Serial_next(); if (c < 0) return false; if (c == what[k]) k++; else k = c == what[0] ? 1 : 0; }
  return true;
}
double Serial_parseFloat() {
  int c = Serial_look();
  while (c >= 0 && c != '-' && (c < '0' || c > '9')) { Serial.read(); c = Serial_look(); }
  bool minus = false;
  double value = 0, place = 0;
  while (c == '-' || c == '.' || (c >= '0' && c <= '9')) {
    if (c == '-') minus = true;
    else if (c == '.') place = 1;
    else if (place > 0) { place /= 10; value += (c - '0') * place; }
    else value = value * 10 + (c - '0');
    Serial.read();
    c = Serial_look();
  }
  return minus ? -value : value;
}
long Serial_parseInt() {
  int c = Serial_look();
  while (c >= 0 && c != '-' && (c < '0' || c > '9')) { Serial.read(); c = Serial_look(); }
  bool minus = false;
  long value = 0;
  while (c == '-' || (c >= '0' && c <= '9')) {
    if (c == '-') minus = true; else value = value * 10 + (c - '0');
    Serial.read();
    c = Serial_look();
  }
  return minus ? -value : value;
}

char* ultoa(unsigned long value, char* to, int base) {
  char back[33];
  int n = 0, k = 0;
  do { int d = value % base; back[n++] = d < 10 ? '0' + d : 'a' + d - 10; value /= base; } while (value > 0);
  while (n > 0) to[k++] = back[--n];
  to[k] = 0;
  return to;
}
char* ltoa(long value, char* to, int base) {
  if (value < 0 && base == 10) { to[0] = '-'; ultoa(-value, to + 1, base); return to; }
  return ultoa(value, to, base);
}
char* itoa(int value, char* to, int base) {
  if (value < 0 && base == 10) { to[0] = '-'; ultoa(-(long) value, to + 1, base); return to; }
  return ultoa((unsigned int) value, to, base);
}
char* utoa(unsigned int value, char* to, int base) { return ultoa(value, to, base); }
char* dtostrf(double value, int width, int digits, char* to) { sprintf(to, "%*.*f", width, digits, value); return to; }

long atol(const char* text) {
  long value = 0;
  bool minus = false;
  while (*text == ' ' || *text == '\t') text++;
  if (*text == '-') { minus = true; text++; } else if (*text == '+') text++;
  while (*text >= '0' && *text <= '9') value = value * 10 + (*text++ - '0');
  return minus ? -value : value;
}
char* strstr(const char* text, const char* what) {
  int n = strlen(what);
  for (; *text != 0; text++) if (strncmp(text, what, n) == 0) return (char*) text;
  return n == 0 ? (char*) text : NULL;
}
char* strrchr(const char* text, int c) {
  char* last = NULL;
  for (; *text != 0; text++) if (*text == c) last = (char*) text;
  return last;
}
char* strtok_rest = NULL;
char* strtok(char* text, const char* between) {
  if (text == NULL) text = strtok_rest;
  if (text == NULL) return NULL;
  while (*text != 0 && strchr(between, *text) != NULL) text++;
  if (*text == 0) { strtok_rest = NULL; return NULL; }
  char* from = text;
  while (*text != 0 && strchr(between, *text) == NULL) text++;
  if (*text == 0) strtok_rest = NULL; else { *text = 0; strtok_rest = text + 1; }
  return from;
}
bool isAlpha(int c) { return isalpha(c); }
bool isDigit(int c) { return isdigit(c); }
bool isAlphaNumeric(int c) { return isalnum(c); }
bool isSpace(int c) { return isspace(c); }
bool isUpperCase(int c) { return isupper(c); }
bool isLowerCase(int c) { return islower(c); }
bool isPrintable(int c) { return c >= 32 && c < 127; }
bool isnan(double x) { return x != x; }
double hypot(double x, double y) { return sqrt(x * x + y * y); }
double square(double x) { return x * x; }
long lround(double x) { return (long) round(x); }
unsigned int makeWord(uint8_t high, uint8_t low) { return ((unsigned int) high << 8) | low; }

/// print() and println() for a class that has write(uint8_t).
#define PRINTS_LIKE_SERIAL \
  int print(String text) { for (unsigned int k = 0; k < text.length(); k++) write((uint8_t) text.charAt(k)); return text.length(); } \
  int print(long value, int base) { return print(String(value, base)); } \
  int print(double value, int digits) { return print(String(value, digits)); } \
  int println() { return print("\r\n"); } \
  int println(String text) { return print(text) + println(); } \
  int println(long value, int base) { return print(value, base) + println(); } \
  int println(double value, int digits) { return print(value, digits) + println(); }
