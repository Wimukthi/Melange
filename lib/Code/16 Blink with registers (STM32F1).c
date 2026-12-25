// The same blinking with the port registers of an STM32F1: pin PA5, or change the numbers.
#include "stm32f1xx.h"

int main(void) {
  RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;      // port A gets its clock
  GPIOA->CRL &= ~(0xFu << (5 * 4));
  GPIOA->CRL |= 0x2u << (5 * 4);           // PA5: an output
  while (1) {
    GPIOA->ODR ^= 1u << 5;
    HAL_Delay(50);
  }
}
