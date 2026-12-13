// Ezek a könyvtárak kellenek a Linuxos fájlműveletekhez, soros porthoz és a poll()-hoz
#include <sys/ioctl.h>    // ioctl() függvényhez (soros port és billentyűzet beállításához)
#include <asm/termbits.h> // struct termios2, TCGETS2, TCSETS2, ICANON, ECHO miatt
#include <poll.h>         // poll() függvényhez és a struct pollfd tömbhöz
#include <stdlib.h>       // exit(), EXIT_FAILURE miatt
#include <stdio.h>        // printf(), sscanf(), perror(), fflush() miatt
#include <string.h>       // strlen() miatt
#include <fcntl.h>        // open(), O_RDWR miatt
#include <unistd.h>       // read(), write(), close(), STDIN_FILENO, STDERR_FILENO miatt

#define SERIAL_SPEED (115200) // Ugyanannak a sebességnek kell lennie, mint a Geckón!
#define MAX_LEN 63            // Ennyi karaktert tudunk gyűjteni egy sorban (+1 a lezáró '\0'-nak)

// Ez a függvény rajzolja ki a terminálba a játékot, ugyanúgy, ahogy a Gecko LCD-jén kinéz:
// Jobb felül a pontszám (eltalált : megjelent), alatta pedig a 7 szegmenshely.
// A számokat a Geckótól érkező "@p ..." üzenetből szedjük ki.
void draw_game(int hunter, int duck, int duckOn, int shot, int shotLvl, int killed, int shown) {
    // Képernyőtörlés és kurzor visszarakása a bal felső sarokba (ANSI kódok),
    // hogy ne lefelé görgesse a terminált, hanem mindig ugyanoda rajzolja újra a pályát
    printf("\033[2J\033[H");

    // Jobb felül a 4 db 7-szegmenses kijelző (killedDucks : shownDucks)
    // %2d mert mindig 2 helyiértéken írja ki a számot, így nem csúszik szét a keret
    printf("                                               +---------+\n");
    printf("  KACSAVADASZ                                  | %2d : %2d |\n", killed, shown);
    printf("                                               +---------+\n\n");

    // 1. SOR: Kacsa (a Gecko LCD felső '-' szegmense)
    // Végigmegyünk mind a 7 oszlopon (0..6): ha itt a kacsa és épp látszik (duckOn == 1), berajzoljuk
    printf("  ");
    for (int i = 0; i < 7; i++) {
        if (duckOn == 1 && i == duck) {
            printf("|---|   ");
        } else {
            printf("|   |   ");
        }
    }
    printf("\n");

    // 2. SOR: Felső lövedék (a Gecko LCD középső felső '|' szegmense)
    printf("  ");
    for (int i = 0; i < 7; i++) {
        if (shotLvl == 2 && i == shot) {
            printf("| | |   ");
        } else {
            printf("|   |   ");
        }
    }
    printf("\n");

    // 3. SOR: Alsó lövedék (a Gecko LCD középső alsó '|' szegmense)
    printf("  ");
    for (int i = 0; i < 7; i++) {
        if (shotLvl == 1 && i == shot) {
            printf("| | |   ");
        } else {
            printf("|   |   ");
        }
    }
    printf("\n");

    // 4. SOR: Vadász (a Gecko LCD alsó '_' szegmense)
    printf("  ");
    for (int i = 0; i < 7; i++) {
        if (i == hunter) {
            printf("|___|   ");
        } else {
            printf("|   |   ");
        }
    }
    printf("\n");

    // Oszlopok sorszámai alul és az irányítási segédlet
    printf("    1       2       3       4       5       6       7\n\n");
    printf("  Iranyitas: [A] Balra | [D] Jobbra | [SPACE] Loves | [Q] Kilepes\n");

}

int main(int argc, char * argv[]) {
    // Megnézzük, hogy indításkor megadtuk-e a soros port nevét (pl. ./kacsavadasz /dev/ttyACM0)
    // Az argc a paraméterek száma (1 a program neve + 1 a port neve = 2)
    if (argc < 2) {
        char s[] = "Hasznalat: ./kacsavadasz /dev/ttyACM0\n";
        write(STDERR_FILENO, (s), strlen(s));
        exit(EXIT_FAILURE);
    }

    // 1. SOROS PORT MEGNYITÁSA
    // Linuxban minden fájl, így a soros portot is az open()-nel nyitjuk meg írásra és olvasásra (O_RDWR).
    int fd = open(argv[1], O_RDWR);
    if (fd == -1) {
        perror(argv[1]); // Ha nem sikerült (pl. nincs jogosultság vagy nincs bedugva), kiírja a hibát
        exit(EXIT_FAILURE);
    }

    // 2. SOROS PORT BEÁLLÍTÁSA (115200 baud, 8N1, nyers mód)
    // Aktuális beállítás kiolvasása
    struct termios2 serial;
    if (ioctl(fd, TCGETS2, &serial) == -1) {
        perror("TCGETS2");
        exit(EXIT_FAILURE);
    }

    serial.c_cflag = CS8 | CREAD | CLOCAL; // 8 adatbit (CS8), vétel engedélyezése (CREAD), helyi vonal (CLOCAL)
    serial.c_iflag = 0;                    // Ne puffereljen és ne módosítson karaktereket! (Nyers mód)
    serial.c_oflag = 0;                    // Kimeneti átalakítások kikapcsolása (pont az menjen ki, amit írunk)
    serial.c_lflag = 0;                    // Sorpufferelés és visszhang kikapcsolása (fontos, különben késik!)
    serial.c_cc[VMIN] = 1;                 // Már 1 bájt érkezésekor térjen vissza az olvasás
    serial.c_cc[VTIME] = 0;                // 0 várakozási idő -> azonnali reakció
    serial.c_ispeed = SERIAL_SPEED;        // Bemeneti sebesség: 115200
    serial.c_ospeed = SERIAL_SPEED;        // Kimeneti sebesség: 115200

    // Új beállítások mentése a soros portra
    if (ioctl(fd, TCSETS2, &serial) == -1) {
        perror("TCSETS2");
        exit(EXIT_FAILURE);
    }

    // 3. BILLENTYŰZET BEÁLLÍTÁSA (hogy ne kelljen Entert nyomni a gombok után)
    // Alapból a terminál vár az Enterre (ICANON) és kiírja a leütött betűt (ECHO).
    // Ezt a kettőt kikapcsoljuk, hogy játék közben azonnal vegye a gombokat és ne rondítsa el a rajzot.
    struct termios2 kb;
    ioctl(STDIN_FILENO, TCGETS2, &kb);     // Lekérjük a jelenlegi billentyűzet beállítást
    // A c_lflag egy bitmező, ahol minden egyes bit egy-egy kapcsoló:
    // - ICANON (Canonical mode): ha 1, a rendszer gyűjti a karaktereket és megvárja az Enter lenyomását.
    // - ECHO: ha 1, a rendszer minden lenyomott billentyűt azonnal kiír a képernyőre.
    // A ~(ICANON | ECHO) bitmaszkot készít (minden bit 1, kivéve ez a kettő, amik 0-k),
    // a &= (bitenkénti ÉS) pedig lenullázza ezt a két kapcsolót, miközben minden más beállítást érintetlenül hagy.
    kb.c_lflag &= ~(ICANON | ECHO);        // Kinullázzuk az ICANON és az ECHO kapcsolókat bitmaszkkal
    ioctl(STDIN_FILENO, TCSETS2, &kb);     // Élesítjük, a program végén majd visszaállítjuk

    // 4. POLL() ELŐKÉSZÍTÉSE (egyszerre két bemenetre figyelünk)
    // A poll() egyszerre figyeli a billentyűzetet (0) és a Geckót (fd).
    struct pollfd fds[2];
    fds[0].fd = STDIN_FILENO; // 0-s elem: billentyűzet
    fds[0].events = POLLIN;   // Akkor szóljon, ha lenyomtunk egy gombot (bejövő adat van)
    fds[1].fd = fd;           // 1-es elem: soros port (Gecko)
    fds[1].events = POLLIN;   // Akkor szóljon, ha a Gecko küldött adatot

    printf("Csatlakozva! Inditsd el a jatekot a Geckon (PB1)...\n");

    char line[MAX_LEN + 1]; // Ide gyűjtjük karakterenként a Geckótól érkező sort
    int idx = 0;            // Ezzel számoljuk, hányadik betűnél tartunk a sorban

    // 5. FŐ JÁTÉKCIKLUS
    while (1) {
        // A program megvárja, amíg valamelyik forráson (billentyűzet vagy soros port) adat érkezik (-1 = nincs időkorlát)
        if (poll(fds, 2, -1) < 0) {
            perror("poll");
            break;
        }

        // 1. ESET: A billentyűzeten nyomtunk meg egy gombot (fds[0])
        if (fds[0].revents == POLLIN) {
            char key;
            // Kiolvassuk azt az 1 leütött billentyűt
            if (read(STDIN_FILENO, &key, 1) == 1) {
                char cmd = 0; // Ezt az 1 betűt fogjuk elküldeni a Geckónak

                if (key == 'a' || key == 'A') cmd = 'L';      // Balra
                else if (key == 'd' || key == 'D') cmd = 'R'; // Jobbra
                else if (key == ' ') cmd = 'S';               // Lövés (Space)
                else if (key == 'q' || key == 'Q') break;     // Kilépés a játékból

                // Ha érvényes gombot nyomtunk, átküldjük a parancsot a Geckónak
                if (cmd != 0) {
                    write(fd, &cmd, 1);
                }
            }
        }

        // 2. ESET: A Gecko küldött adatot a soros porton (fds[1])
        // Mivel a karakterek egyesével jönnek, addig gyűjtjük őket a 'line' tömbbe,
        // amíg meg nem érkezik a sor végét jelző '\n' (sortörés).
        if (fds[1].revents == POLLIN) {
            char ch;
            if (read(fd, &ch, 1) == 1) {
                if (ch == '\n') {
                    line[idx] = '\0'; // Lezárjuk a szöveget a C szabályai szerint
                    idx = 0;          // Nullázzuk az indexet, hogy a következő sor elölről induljon

                    int hunter, duck, duckOn, shot, shotLvl, killed, shown;

                    // Az sscanf kiszedi a vesszővel elválasztott 7 számot a "@p ..." sorból.
                    // Ha mind a 7 megvan (== 7), kirajzoljuk az új állást:
                    if (sscanf(line, "@p %d,%d,%d,%d,%d,%d,%d",
                               &hunter, &duck, &duckOn, &shot, &shotLvl, &killed, &shown) == 7) {
                        draw_game(hunter, duck, duckOn, shot, shotLvl, killed, shown);
                    }
                    // Ha "@o ..." jött (Game Over a 25. kacsa után), kiírjuk az eredményt és kilépünk:
                    else if (sscanf(line, "@o %d,%d", &killed, &shown) == 2) {
                        printf("\n*** JATEK VEGE! Vegeredmeny: %d / %d ***\n", killed, shown);
                        break;
                    }
                } else if (idx < MAX_LEN) {
                    // Ha még nem sortörés jött, eltesszük a betűt és lépünk a következő helyre
                    line[idx++] = ch;
                }
            }
        }
    }

    // 6. TAKARÍTÁS KILÉPÉSKOR
    // Visszakapcsoljuk az ICANON (Enter) és ECHO (betűkiírás) biteket,
    // különben kilépés után nem látnánk a terminálban, amit begépelünk!
    kb.c_lflag |= (ICANON | ECHO);
    ioctl(STDIN_FILENO, TCSETS2, &kb);

    // Soros port szabályos lezárása
    close(fd);

    return 0;
}
