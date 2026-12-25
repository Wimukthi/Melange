// The same blinking on an 8051, as with the Keil and SDCC compilers.
#include <reg51.h>

sbit LED = P1^0;

void main(void) {
  while (1) {
    LED = !LED;
    delay(50);
  }
}
