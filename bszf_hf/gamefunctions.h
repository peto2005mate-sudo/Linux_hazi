/****************************************************************************
 * FÜGGVÉNY DEKLARÁCIÓK (Prototípusok)
 ****************************************************************************/

#ifndef GAMEFUNCTIONS_H
#define GAMEFUNCTIONS_H

// Kezdőképernyő és nehézségi szint (1-4) kiválasztása a csúszkával és PB1 gombbal
int game_setup(void);

// Új véletlenszerű kacsapozíció (0-6) generálása úgy, hogy ne ismétlődjön az előző
int getDuckPos(int duckPosBefore);

// Eredmény (eltalált : megjelent kacsák) megjelenítése a numerikus LCD-n
void killedShownRatio(int killedDucks, int shownDucks);

#endif
