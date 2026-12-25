// The same blinking without Arduino's functions: main() and the port registers of an AVR.
#include <avr/io.h>
#include <util/delay.h>

int main(void) {
  DDRB |= (1 << PB1);        // pin PB1 is an output
  while (1) {
    PORTB ^= (1 << PB1);     // turn it over
    _delay_ms(50);
  }
}
