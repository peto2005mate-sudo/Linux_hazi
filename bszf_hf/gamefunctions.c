/****************************************************************************
 * INCLUDES (Szükséges könyvtárak)
 ****************************************************************************/
#include <stdlib.h>       // rand() függvényhez
#include "caplesense.h"   // Kapacitív érintőcsúszka kezeléséhez
#include "em_gpio.h"      // Nyomógombok állapotának beolvasásához
#include "segmentlcd.h"   // Szegmenses LCD vezérléséhez
#include "uart_linux.h"   // Elérhetővé teszi az UART_Comm_TryReadChar() függvény deklarációját

/****************************************************************************
 * FUNCTIONS (Játéklogikai segédfüggvények)
 ****************************************************************************/

/**
 * Játék előtti nehézségi szint kiválasztó menü.
 * A felhasználó a kapacitív csúszkával állítja a szintet (1-4),
 * és a PB1 (Port B, 10-es láb) nyomógombbal erősíti meg.
 * Visszatérés: a kiválasztott nehézségi szint (1: könnyű .. 4: nagyon nehéz)
 */
int game_setup(void){
  int diffLvl = 1; // Alapértelmezett nehézségi szint
  int sliderPos;

  // Kiírjuk a felső sorra a "dIFFLVL" feliratot, a számkijelzőre pedig az 1-est
  SegmentLCD_Write("dIFFLVL");
  SegmentLCD_Number(diffLvl);

  uint8_t cmd; // Ebben tároljuk a Linuxról érkező karaktert.

  // Várakozunk, amíg a PB1 gombot (Port B, Pin 10) le nem nyomják (active-low -> lenyomva 0)
  while(GPIO_PinInGet(gpioPortB, 10) != 0){

   // LINUXRÓL ÉRKEZŐ NEHÉZSÉGI SZINT FELDOLGOZÁSA
    // A soros porton kapott '1'–'4' karaktert nehézségi szintté alakítja,
    // majd megjeleníti a kiválasztott értéket a Gecko LCD-kijelzőjén.
    //-----------------------------------------------------------------------------------
      if (UART_Comm_TryReadChar(&cmd)) { // Megnézzük, érkezett-e karakter a Linux felől.
          if (cmd >= '1' && cmd <= '4') { // Ellenőrizzük, hogy a karakter 1, 2, 3 vagy 4.
              diffLvl = cmd - '0'; // Beállítjuk a Linuxról kapott nehézségi szintet.
              SegmentLCD_Number(diffLvl); // Megjelenítjük a kiválasztott szintet a Gecko kijelzőjén.
          } // Lezárjuk a nehézségi érték ellenőrzését.
      } // Lezárjuk a Linuxról érkező karakter feldolgozását.
    //-----------------------------------------------------------------------------------


    
      // Csúszka pozíciójának lekérdezése (0..48 között ad értéket, érintés nélkül -1)
      sliderPos = CAPLESENSE_getSliderPosition();

      // Csak akkor módosítunk, ha a felhasználó megérintette a csúszkát
      if(sliderPos >= 0){
          // 0..48 tartomány leosztása 1..4 közé (48 / 12 + 1 = 5 lenne, ezért van a felső korlát)
          diffLvl = sliderPos / 12 + 1;

          // Felső szaturáció: maximum 4-es nehézségi szint lehet
          if(diffLvl > 4){
              diffLvl = 4;
          }
          // Aktuális szint megjelenítése a numerikus kijelzőn
          SegmentLCD_Number(diffLvl);
      }
  }

  // Kijelző letörlése a játék indulása előtt
  SegmentLCD_NumberOff();
  SegmentLCD_Write("");

  return diffLvl;
}

/**
 * Új pozíciót sorsol a kacsának a 7 alsó karakterhely (0..6) egyikére.
 * Garantálja, hogy a kacsa ne ugyanazon a helyen jelenjen meg kétszer egymás után.
 * duckPosBefore Az előző kacsa pozíciója
 * Visszatérés: Az új kacsapozíció (0..6)
 */
int getDuckPos(int duckPosBefore){
  int duckPos = rand() % 7; // Véletlenszám 0 és 6 között

  // Addig sorsolunk újra, amíg eltérő pozíciót nem kapunk
  while(duckPosBefore == duckPos){
      duckPos = rand() % 7;
  }
  return duckPos;
}

/**
 * Az eltalált és a már megjelent kacsák arányát írja ki a 4 jegyű numerikus LCD-re.
 * A középső kettősponttal együtt (pl. 05:12) jelenik meg az eredmény.
 * killedDucks: Eltalált kacsák száma (felső 2 számjegy)
 * shownDucks:  Megjelent kacsák száma (alsó 2 számjegy)
 */
void killedShownRatio(int killedDucks, int shownDucks){
  // Eltoljuk két helyiértékkel balra az eltalált kacsák számát, és hozzáadjuk az összeset
  int NumberForLCD = killedDucks * 100 + shownDucks;
  SegmentLCD_Number(NumberForLCD);
}
