// The same blinking with the port registers of an MSP430.
#include <msp430.h>

int main(void) {
  WDTCTL = WDTPW | WDTHOLD;                // stop the watchdog
  P1DIR |= BIT0;                           // P1.0 is an output
  while (1) {
    P1OUT ^= BIT0;
    __delay_cycles(50000);
  }
}
