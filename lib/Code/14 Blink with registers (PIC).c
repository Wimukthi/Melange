// The same blinking with the port registers of a PIC, as with the XC8 compiler.
#include <xc.h>
#define _XTAL_FREQ 4000000

void main(void) {
  TRISBbits.TRISB1 = 0;      // pin RB1 is an output
  while (1) {
    PORTBbits.RB1 = !PORTBbits.RB1;
    __delay_ms(50);
  }
}
