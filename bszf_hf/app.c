/***************************************************************************//**
 * @file
 * @brief Top level application functions
 *******************************************************************************
 * # License
 * <b>Copyright 2020 Silicon Laboratories Inc. www.silabs.com</b>
 *******************************************************************************
 *
 * The licensor of this software is Silicon Laboratories Inc. Your use of this
 * software is governed by the terms of Silicon Labs Master Software License
 * Agreement (MSLA) available at
 * www.silabs.com/about-us/legal/master-software-license-agreement. This
 * software is distributed to you in Source Code format and is governed by the
 * sections of the MSLA applicable to Source Code.
 *
 ******************************************************************************/

/******************************************************************************
 * INCLUDES
 ******************************************************************************/
#include "segmentlcd_individual.h" // Egyedi LCD szegmensek (pl. a, d, j, p) vezérléséhez
#include "segmentlcd.h"            // Magasabb szintű LCD függvényekhez (szöveg, szám)
#include "caplesense.h"            // Kapacitív érintőcsúszka meghajtó
#include "em_device.h"             // EFM32 Giant Gecko regiszter definíciók
#include "em_cmu.h"                // Órajel-kezelés (Clock Management Unit)
#include "em_gpio.h"               // GPIO lábak (nyomógombok) kezelése
#include "gamefunctions.h"         // Saját játéklogikai függvények
#include <stdlib.h>                // srand() véletlenszám-generátor inicializáláshoz

//LINUX programhoz:
#include <stdio.h>
#include "uart_linux.h"

/******************************************************************************
 * GLOBÁLIS VÁLTOZÓK
 ******************************************************************************/

// LCD felső és alsó karaktersorának szegmens-tömbjei (7-7 karakter)
SegmentLCD_UpperCharSegments_TypeDef upperCharSegments[SEGMENT_LCD_NUM_OF_UPPER_CHARS];
SegmentLCD_LowerCharSegments_TypeDef lowerCharSegments[SEGMENT_LCD_NUM_OF_LOWER_CHARS];

int diffLvl = 0;          // Kiválasztott nehézségi szint (1..4)
//----------------
int sliderPos = 0;            // Nyers csúszka pozíció (0..48 vagy -1)
int sliderDownsc = 0;     // Leskálázott vadász pozíció (0..6, alapból a bal szélen)

int duckPos = -1;         // Aktuális kacsa pozíciója (0..6), -1 kezdetben
int duckVisible = 0;      // Hátralévő idő (50 ms-os ciklusokban), amíg az élő kacsa látszik
int duckPosBefore;        // Előző kacsa pozíciója (hogy ne ugyanoda kerüljön)
int hitDuckPos;           // Az eltalált kacsa pozíciója a villogtatáshoz
int hitToggleTime = 0;    // Hátralévő idő (ciklusokban) az eltalált kacsa villogásához
int killedDucks = 0;      // Eltalált kacsák számlálója
int shownDucks = 0;       // Összes megjelent kacsa számlálója (max 25)

int wasPushed = 1;        // Előző ciklusbeli gombállapot (1 = felengedve, élérzékeléshez!)
int isPushed = 1;         // Aktuális gombállapot (1 = felengedve, 0 = lenyomva)
int shotPos;              // Annak a mezőnek az indexe (0..6), ahová lőttünk
int shotVisible = 0;      // Hátralévő idő (ciklusokban) a lövés animációjához

// Ezredmásodperces rendszeridő számláló (SysTick megszakítás növeli)
volatile uint32_t msTicks;

/**
 * SysTick megszakításkezelő rutin (1 ms-onként fut le).
 */
void SysTick_Handler(void)
{
  msTicks++;
}

/**
 *  Blokkoló késleltető függvény ezredmásodpercben.
 *  dlyTicks Késleltetés hossza ms-ban
 */
void Delay(uint32_t dlyTicks)
{
  uint32_t curTicks;

  curTicks = msTicks;
  // Megvárjuk, amíg az msTicks számláló eléri a kívánt különbséget
  while ((msTicks - curTicks) < dlyTicks) ;
}

/***************************************************************************//**
 * Alkalmazás inicializálása (egyszer fut le indításkor a main-ből).
 ******************************************************************************/
void app_init(void)
{
  // Szegmenses LCD és kapacitív csúszka inicializálása (boost kikapcsolva)
  SegmentLCD_Init(false);
  CAPLESENSE_Init(false);

  //LINUXHOZ UART CONFIG
  UART_Comm_Init();


  // SysTick időzítő beállítása 1 kHz-re (1 ms-os periódusidő)
  if (SysTick_Config(CMU_ClockFreqGet(cmuClock_CORE) / 1000)) {
    while (1) ; // Hiba esetén végtelen ciklus
  }

  // GPIO periféria órajelének engedélyezése
  CMU_ClockEnable(cmuClock_GPIO, true);
  // PB0 (Port B, Pin 9) és PB1 (Port B, Pin 10) beállítása digitális bemenetként
  GPIO_PinModeSet(gpioPortB, 9, gpioModeInput, 0);
  GPIO_PinModeSet(gpioPortB, 10, gpioModeInput, 0);

  // Nehézségi szint kiválasztása (addig blokkol, amíg PB1-et meg nem nyomják)
  diffLvl = game_setup();

  // Véletlenszám-generátor inicializálása: a menüben eltöltött idő (msTicks)
  // adja a seed-et, így minden indításkor más sorrendben jönnek a kacsák!
  srand(msTicks);

  // Visszaszámlálás a játék indítása előtt: 3333 -> 2222 -> 1111 (1-1 mp-ig)
  int i = 3333;
  while(i != 0){
      SegmentLCD_Number(i);
      i = i-1111;
      Delay(1000);
  }
  SegmentLCD_NumberOff();
}

/***************************************************************************//**
 * Fő játékciklus (a main while(1) ciklusa hívja folyamatosan).
 * A végén lévő Delay(50) miatt kb. 50 ms-onként (20 Hz) hajtódik végre egy lépés.
 ******************************************************************************/
void app_process_action(void)
{
  // 1. KIJELZŐ PUFFER TÖRLÉSE
  // Minden ciklusban kinullázzuk az alsó 7 karakter összes szegmensét, majd újraépítjük a képet
  for (uint8_t p = 0; p < SEGMENT_LCD_NUM_OF_LOWER_CHARS; p++) {
      lowerCharSegments[p].raw = 0;
  }
  // Kettőspont bekapcsolása a numerikus kijelzőn (eltalált : megjelent elválasztásához)
  SegmentLCD_Symbol(LCD_SYMBOL_COL10, 1);

  // 2. JÁTÉK VÉGE (GAME OVER) ELLENŐRZÉS
  // Ha már megjelent 25 kacsa, az utolsó is eltűnt, és a találati villogás is lezajlott:
  if(shownDucks == 25 && duckVisible <= 0 && hitToggleTime == 0){

      printf("@o %d,%d\n", killedDucks, shownDucks); // <--- Szólunk a Linuxnak, hogy vége!

      SegmentLCD_AllOff();                       // Minden szegmens törlése
      SegmentLCD_Symbol(LCD_SYMBOL_COL10, 1);    // Kettőspont visszakapcsolása
      killedShownRatio(killedDucks, shownDucks); // Végeredmény kiírása
      SegmentLCD_Write("OVER");                  // "OVER" felirat megjelenítése
      while(1){
          ; // Játék megállítása (csak Reset gombbal indítható újra)
      }
  }


  


  // 3. VADÁSZ POZÍCIÓJÁNAK BEOLVASÁSA (CSÚSZKA)
  sliderPos = CAPLESENSE_getSliderPosition();

  // Csak akkor frissítjük a vadász helyét, ha megérintettük a csúszkát (sliderPos >= 0).
  // Ha elengedjük, a vadász az utolsó ismert pozícióban (sliderDownsc) marad!
  if(sliderPos >= 0){
      sliderDownsc = sliderPos / 7; // 0..48 tartomány leosztása 7 mezőre (0..6)
      if(sliderDownsc > 6){
          sliderDownsc = 6;         // Felső korlát védelme
      }
  }
  
  // LINUX PARANCSOK FELDOLGOZÁSA
    uint8_t cmd;
    bool linuxShoot = false;

    if (UART_Comm_TryReadChar(&cmd)) {
        if (cmd == 'L' && sliderDownsc > 0) sliderDownsc--;
        if (cmd == 'R' && sliderDownsc < 6) sliderDownsc++;
        if (cmd == 'S') linuxShoot = true;
    }

  
  // Vadász megjelenítése: az adott karakter legalsó vízszintes ('d') szegmense
  lowerCharSegments[sliderDownsc].d = 1;

  // 4. ÚJ KACSA GENERÁLÁSA (SPAWN)
  // Csak akkor jön új kacsa, ha az előző már lejárt/lelőtték, ÉS a villogás is befejeződött
  if( duckVisible <= 0 && hitToggleTime == 0 ){
      duckPosBefore = duckPos;
      duckPos = getDuckPos(duckPosBefore); // Új hely sorsolása (nem lehet ugyanaz)
      shownDucks++;                        // Megjelent kacsák számlálójának növelése

      // Nehézségi szinttől függően beállítjuk, hány 50 ms-os ciklusig él a kacsa
      switch(diffLvl){
        case 1: duckVisible = 20; break;    // 20 * 50 ms = 1000 ms (1.0 mp)
        case 2: duckVisible = 18; break;    // 18 * 50 ms = 900  ms (0.9 mp)
        case 3: duckVisible = 16; break;    // 16 * 50 ms = 800  ms (0.8 mp)
        case 4: duckVisible = 12; break;    // 12 * 50 ms = 600  ms (0.6 mp)
      }
  }

  // 5. LÖVÉS ÉS TALÁLAT ELLENŐRZÉS (PB0 GOMB - ÉLÉRZÉKELÉSSEL)
  isPushed = GPIO_PinInGet(gpioPortB, 9); // PB0 beolvasása (0 = lenyomva)

  // Lefutó él detektálása (most 0, de az előző ciklusban még 1 volt).
  // Ez akadályozza meg, hogy a gomb folyamatos nyomva tartásával "géppuskázni" lehessen!


  //LINUXHOZ linuxShoot feltetel ha a linux felol jott loves gomb
  if((isPushed == 0 && wasPushed != 0) || linuxShoot){
      shotPos = sliderDownsc;  // Lövés oszlopának rögzítése
      shotVisible = 6;         // Lövés animáció hossza (6 * 50 ms = 300 ms)

      // Találat feltételei:
      // 1) A kacsa még él (duckVisible > 0)
      // 2) Nem egy már eltalált kacsa villog éppen (hitToggleTime == 0)
      // 3) A vadász ugyanabban az oszlopban áll, mint a kacsa (sliderDownsc == duckPos)
      if(duckVisible > 0 && hitToggleTime == 0 && sliderDownsc == duckPos){
          hitDuckPos = duckPos;  // Eltalált kacsa helyének mentése a villogáshoz
          hitToggleTime = 12;    // Villogási animáció hossza (12 * 50 ms = 600 ms)
          duckVisible = 0;       // Élő kacsa állapot megszüntetése
          killedDucks++;         // Találatok számának növelése
      }
  }
  wasPushed = isPushed; // Aktuális gombállapot elmentése a következő ciklushoz

  // 6. LÖVÉS ANIMÁCIÓ KIRAJZOLÁSA (Felfelé haladó lövedék)
  if(shotVisible > 0){
      if(shotVisible >= 4){
          // Első 3 ciklusban (6, 5, 4): az alsó függőleges ('p') szegmens világít
          lowerCharSegments[shotPos].p = 1;
      }
      else {
          // Következő 3 ciklusban (3, 2, 1): a felső függőleges ('j') szegmens világít
          lowerCharSegments[shotPos].j = 1;
      }
      shotVisible--; // Animációs számláló csökkentése
  }

  // 7. KACSA KIRAJZOLÁSA (Vagy eltalált villogó kacsa, vagy élő kacsa)
  if(hitToggleTime > 0){
      // Eltalált kacsa villogtatása (12 ciklus alatt kétszer villan fel 3-3 ciklusra):
      // 12..10: OFF | 9..7: ON | 6..4: OFF | 3..1: ON
      if((hitToggleTime <= 9 && hitToggleTime > 6) || hitToggleTime <= 3){
          lowerCharSegments[hitDuckPos].a = 1; // Felső vízszintes ('a') szegmens
      }
      hitToggleTime--;

  } else if(duckVisible > 0){
      // Élő kacsa folyamatos megjelenítése a felső vízszintes ('a') szegmensen
      lowerCharSegments[duckPos].a = 1;
      duckVisible--; // Hátralévő élettartam csökkentése
  }

  // 8. HARDVER FRISSÍTÉSE ÉS IDŐZÍTÉS

  // Megnézzük, mit rajzoltunk ki az LCD-re, és ugyanazt küldjük el a Linuxnak:
    int duckOn = 0;
    if (duckPos >= 0 && lowerCharSegments[duckPos].a == 1) {
        duckOn = 1; // Ha az LCD-n világít a kacsa szegmense (akár él, akár villog), akkor 1
    }
    int shotLevel = 0; // 0 = nincs lövés
    if (lowerCharSegments[shotPos].p) shotLevel = 1; // alsó lövés szegmens
    if (lowerCharSegments[shotPos].j) shotLevel = 2; // felső lövés szegmens

    printf("@p %d,%d,%d,%d,%d,%d,%d\n",
           sliderDownsc,
           duckPos,
           duckOn,
           shotPos,
           shotLevel,
           killedDucks,
           shownDucks);
    //------------------------
      fflush(stdout); // Azonnal továbbítja az üzenetet a soros kapcsolaton.
    //------------------------

  SegmentLCD_LowerSegments(lowerCharSegments);   // Összeállított alsó szegmenskép kiküldése az LCD-re
  killedShownRatio(killedDucks, shownDucks);     // Pontszám frissítése a jobb felső kijelzőn
  Delay(50);                                     // 50 ms várakozás (ez határozza meg a játék sebességét)
}


