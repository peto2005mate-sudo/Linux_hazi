#include "uart_linux.h"
#include "em_device.h"
#include "em_cmu.h"
#include "em_usart.h"
#include "em_gpio.h"
#include <stdio.h>

// Globális változók az IRQ és a főciklus közötti kommunikációhoz
static volatile uint8_t rxData = 0;       // Ide mentjük a beérkezett karaktert
static volatile bool rxDataReady = false; // Jelzőbit: igaz, ha van új adat


// UART inicializálása
void UART_Comm_Init(void)
{
    // 1. Órajelek bekapcsolása
    CMU_ClockEnable(cmuClock_GPIO, true);
    CMU_ClockEnable(cmuClock_UART0, true);

    // 2. Board Controller (USB-soros átalakító) bekapcsolása a kártyán
    GPIO_PinModeSet(gpioPortF, 7, gpioModePushPull, 1);

    // 3. UART0 alapbeállításainak betöltése (115200 baud, 8N1)
    USART_InitAsync_TypeDef UART0_init = USART_INITASYNC_DEFAULT;
    USART_InitAsync(UART0, &UART0_init);

    // 4. Fizikai lábak (PE0 = TX, PE1 = RX) beállítása
    GPIO_PinModeSet(gpioPortE, 0, gpioModePushPull, 1);
    GPIO_PinModeSet(gpioPortE, 1, gpioModeInput, 0);

    // 5. Lábak összekötése a belső UART0 modullal (Location 1)
    UART0->ROUTE = UART_ROUTE_LOCATION_LOC1;
    UART0->ROUTE |= UART_ROUTE_TXPEN | UART_ROUTE_RXPEN;

    // 6. Vételi megszakítás (interrupt) engedélyezése
    USART_IntEnable(UART0, USART_IF_RXDATAV);
    NVIC_ClearPendingIRQ(UART0_RX_IRQn);
    NVIC_EnableIRQ(UART0_RX_IRQn);
}


// 1. Megszakításkezelő rutin (ISR) - Akkor fut le, ha jön egy bájt a Linuxtól
void UART0_RX_IRQHandler(void)
{
    rxData = (uint8_t)USART_RxDataGet(UART0); // Kiolvassuk a hardverből
    rxDataReady = true;                       // Szólunk a főciklusnak, hogy van adat
}

// 2. Nem blokkoló kiolvasó függvény - Ezt hívja a játék főciklusa
bool UART_Comm_TryReadChar(uint8_t *data)
{
    if (!rxDataReady) {
        return false; // Nincs új karakter, azonnal visszatérünk
    }

    *data = rxData;      // Átadjuk a karaktert a hívónak
    rxDataReady = false; // Töröljük a jelzőbitet (feldolgoztuk)
    return true;
}

// 4. A printf() háttere (felüldefiniáljuk a gyári weak _write függvényt)
int _write(int file, char *data, int len)
{
    (void)file; // Ez csak azért kell, hogy a fordító ne szóljon a nem használt 'file' paraméter miatt

    for (int ww = 0; ww < len; ww++) {
        USART_Tx(UART0, (uint8_t)data[ww]); // Karakterenként kiküldjük az UART0-ra
    }
    return len;
}
