

#ifndef UART_LINUX_H_
#define UART_LINUX_H_

#include <stdint.h>
#include <stdbool.h>

// UART kommunikáció inicializálása
void UART_Comm_Init(void);

// Egy beérkezett karakter kiolvasása.
// true, ha volt karakter; false, ha nincs új adat.
bool UART_Comm_TryReadChar(uint8_t *data);


#endif /* UART_LINUX_H_ */
