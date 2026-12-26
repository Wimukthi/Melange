// SoftwareSerial.h - a serial port on any two pins, made by the program itself.  As on a real chip the program stands
// still while a byte goes out or comes in, and one port listens at a time.
#pragma once
#define _SS_MAX_RX_BUFF 64

uint8_t SoftwareSerial_bytes[_SS_MAX_RX_BUFF];
volatile uint8_t SoftwareSerial_in = 0, SoftwareSerial_out = 0;
int SoftwareSerial_rx = -1;
double SoftwareSerial_bit = 104;
bool SoftwareSerial_over = false;

void SoftwareSerial_edge() {   // a start bit begins: the middles of the 8 bits after it
  if (digitalRead(SoftwareSerial_rx)) return;
  uint8_t c = 0;
  unsigned long from = micros();
  for (uint8_t k = 0; k < 8; k++) {
    unsigned long at = (k + 1.5) * SoftwareSerial_bit;
    unsigned long gone = micros() - from;
    if (at > gone) delayMicroseconds(at - gone);
    if (digitalRead(SoftwareSerial_rx)) c |= 1 << k;
  }
  unsigned long stop = 9.5 * SoftwareSerial_bit, gone = micros() - from;   // into the stop bit: edges in the byte are no starts
  if (stop > gone) delayMicroseconds(stop - gone);
  uint8_t next = (SoftwareSerial_in + 1) % _SS_MAX_RX_BUFF;
  if (next == SoftwareSerial_out) SoftwareSerial_over = true;
  else { SoftwareSerial_bytes[SoftwareSerial_in] = c; SoftwareSerial_in = next; }
}

class SoftwareSerial {
  int rx, tx;
  double bit = 104;
public:
  SoftwareSerial(int rxPin, int txPin, bool inverted = false) : rx(rxPin), tx(txPin) { }
  void begin(long baud) {
    bit = 1000000.0 / baud;
    digitalWrite(tx, HIGH);
    pinMode(tx, OUTPUT);
    digitalWrite(tx, HIGH);
    pinMode(rx, INPUT_PULLUP);
    listen();
  }
  bool listen() {
    if (SoftwareSerial_rx == rx) return false;
    if (SoftwareSerial_rx >= 0) detachInterrupt(SoftwareSerial_rx);
    SoftwareSerial_rx = rx; SoftwareSerial_bit = bit;
    SoftwareSerial_in = SoftwareSerial_out = 0;
    attachInterrupt(rx, SoftwareSerial_edge, FALLING);
    return true;
  }
  bool isListening() { return SoftwareSerial_rx == rx; }
  bool overflow() { bool was = SoftwareSerial_over; SoftwareSerial_over = false; return was; }
  void end() { if (isListening()) { detachInterrupt(rx); SoftwareSerial_rx = -1; } }
  int available() { return isListening() ? (SoftwareSerial_in + _SS_MAX_RX_BUFF - SoftwareSerial_out) % _SS_MAX_RX_BUFF : 0; }
  int peek() { return available() ? SoftwareSerial_bytes[SoftwareSerial_out] : -1; }
  int read() {
    if (!available()) return -1;
    uint8_t c = SoftwareSerial_bytes[SoftwareSerial_out];
    SoftwareSerial_out = (SoftwareSerial_out + 1) % _SS_MAX_RX_BUFF;
    return c;
  }
  void flush() { }
  int write(uint8_t c) {
    unsigned int bits = ((unsigned int) c << 1) | 0x200;   // a start bit, the byte, a stop bit
    noInterrupts();
    unsigned long from = micros();
    for (uint8_t k = 0; k < 10; k++) {
      digitalWrite(tx, (bits >> k) & 1);
      unsigned long until = (k + 1) * bit, gone = micros() - from;
      if (until > gone) delayMicroseconds(until - gone);
    }
    interrupts();
    return 1;
  }
  PRINTS_LIKE_SERIAL
};
