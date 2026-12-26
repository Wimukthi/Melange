// LiquidCrystal.h - text displays with an HD44780, on 4 or 8 data pins.  The pins do all a real display needs.
#pragma once

class LiquidCrystal {
  int rs, enable, count, rows = 2, shown = 4, entry = 2;
  int data[8];
  void pulse() { digitalWrite(enable, LOW); delayMicroseconds(1); digitalWrite(enable, HIGH); delayMicroseconds(1); digitalWrite(enable, LOW); delayMicroseconds(100); }
  void put(uint8_t value) { for (int k = 0; k < count; k++) digitalWrite(data[k], (value >> k) & 1); pulse(); }
  void send(uint8_t value, int level) { digitalWrite(rs, level); if (count == 8) put(value); else { put(value >> 4); put(value & 15); } }
  void pins(int a, int b, int c, int d) { data[0] = a; data[1] = b; data[2] = c; data[3] = d; }
public:
  LiquidCrystal(int rsPin, int enablePin, int d4, int d5, int d6, int d7) : rs(rsPin), enable(enablePin), count(4) { pins(d4, d5, d6, d7); }
  LiquidCrystal(int rsPin, int rwPin, int enablePin, int d4, int d5, int d6, int d7) : rs(rsPin), enable(enablePin), count(4) { pins(d4, d5, d6, d7); pinMode(rwPin, OUTPUT); digitalWrite(rwPin, LOW); }
  LiquidCrystal(int rsPin, int enablePin, int d0, int d1, int d2, int d3, int d4, int d5, int d6, int d7) : rs(rsPin), enable(enablePin), count(8) { pins(d0, d1, d2, d3); data[4] = d4; data[5] = d5; data[6] = d6; data[7] = d7; }
  void begin(int columns, int lines, int dots = 0) {
    rows = lines;
    pinMode(rs, OUTPUT); pinMode(enable, OUTPUT);
    for (int k = 0; k < count; k++) pinMode(data[k], OUTPUT);
    delay(50);
    digitalWrite(rs, LOW); digitalWrite(enable, LOW);
    if (count == 4) { put(3); delayMicroseconds(4500); put(3); delayMicroseconds(4500); put(3); delayMicroseconds(150); put(2); }
    else { command(0x30); delayMicroseconds(4500); command(0x30); delayMicroseconds(150); }
    command(0x20 | (count == 8 ? 0x10 : 0) | (lines > 1 ? 8 : 0));
    display(); clear(); command(4 | entry);
  }
  void command(uint8_t value) { send(value, LOW); }
  int write(uint8_t value) { send(value, HIGH); return 1; }
  void clear() { command(1); delayMicroseconds(2000); }
  void home() { command(2); delayMicroseconds(2000); }
  void setCursor(int column, int row) { command(0x80 | (column + (row & 1 ? 0x40 : 0) + (row & 2 ? 20 : 0))); }
  void display() { shown |= 4; command(8 | shown); }
  void noDisplay() { shown &= ~4; command(8 | shown); }
  void cursor() { shown |= 2; command(8 | shown); }
  void noCursor() { shown &= ~2; command(8 | shown); }
  void blink() { shown |= 1; command(8 | shown); }
  void noBlink() { shown &= ~1; command(8 | shown); }
  void scrollDisplayLeft() { command(0x18); }
  void scrollDisplayRight() { command(0x1C); }
  void leftToRight() { entry |= 2; command(4 | entry); }
  void rightToLeft() { entry &= ~2; command(4 | entry); }
  void autoscroll() { entry |= 1; command(4 | entry); }
  void noAutoscroll() { entry &= ~1; command(4 | entry); }
  void createChar(int place, const uint8_t* dots) { command(0x40 | ((place & 7) << 3)); for (int k = 0; k < 8; k++) write(dots[k]); }
  PRINTS_LIKE_SERIAL
};
