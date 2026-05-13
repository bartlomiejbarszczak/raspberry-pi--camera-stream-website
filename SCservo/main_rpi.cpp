/*
 * Sterowanie serwami na Raspberry Pi
 * Zamiana implementacji Arduino na Linux/Raspberry Pi
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <fcntl.h>
#include <ctype.h>
#include "SCSCL.h"
#include <cmath>

SCSCL sc;

// Konfiguracja ID serw
#define ID_X 2
#define ID_Y 1

// Krok obrotu w stopniach przy jednym naciśnięciu klawisza
const float KROK = 1.0;

// Aktualne pozycje serw w stopniach (zaczynamy od środka, czyli 0)
float posX = 0;
float posY = 0;

int deg2sig(float stopnie, int id) {
  if(id == 1)
    return (int)round(540 + (stopnie * (1023.0 / 300.0)));
  else if(id == 2)
    return (int)round(475 + (stopnie * (1023.0 / 300.0)));
  
  return 512;
}

void aktualizujSerwa() {
  sc.WritePos(ID_X, deg2sig(posX, ID_X), 0, 1500);
  sc.WritePos(ID_Y, deg2sig(posY, ID_Y), 0, 1500);
}

void usleep_ms(int ms) {
  usleep(ms * 1000);
}

void prezentacja() {
  printf("Uruchamiam prezentacje...\n");
  
  // 1. Powrót do centrum
  posX = 0; posY = 0;
  aktualizujSerwa();
  //usleep_ms(1000);

  // 2. Ruch w osi X (lewo-prawo)
  posX = -90; aktualizujSerwa(); //usleep_ms(1200);
  posX = 90;  aktualizujSerwa(); //usleep_ms(1200);
  posX = 0;   aktualizujSerwa(); //usleep_ms(800);

  // 3. Ruch w osi Y (góra-dół) zgodnie z Twoimi limitami
  posY = 30;  aktualizujSerwa(); //usleep_ms(800);
  posY = -72; aktualizujSerwa(); //usleep_ms(1200);
  posY = 0;   aktualizujSerwa(); //usleep_ms(800);

  // 4. Ruch po okręgu/kwadracie (obie osie naraz)
  posX = -90; posY = 30;  aktualizujSerwa(); //usleep_ms(1200);
  posX = 90;  posY = 30;  aktualizujSerwa(); //usleep_ms(1200);
  posX = 90;  posY = -72; aktualizujSerwa(); //usleep_ms(1200);
  posX = -90; posY = -72; aktualizujSerwa(); //usleep_ms(1200);

  // 5. Powrót do startu
  posX = 0; posY = 0;
  aktualizujSerwa();
  printf("Prezentacja zakonczona.\n");
}

// Ustawienie termianlu na tryb surowy do odczytywania klawiszy
void set_raw_mode(int fd, int enable) {
  struct termios tty;
  tcgetattr(fd, &tty);
  
  if (enable) {
    tty.c_lflag &= ~(ICANON | ECHO);
    tty.c_cc[VTIME] = 0;  // Nieblokujący odczyt
    tty.c_cc[VMIN] = 0;
  } else {
    tty.c_lflag |= (ICANON | ECHO);
  }
  
  tcsetattr(fd, TCSANOW, &tty);
}

int main() {
  printf("===== Sterowanie serwami WSAD na Raspberry Pi =====\n");
  printf("W / S -> Oś Y (Góra/Dół)\n");
  printf("A / D -> Oś X (Lewo/Prawo)\n");
  printf("Spacja -> Powrót do środka\n");
  printf("P -> Prezentacja\n");
  printf("Q -> Wyjście\n");
  printf("=====================================================\n\n");

  // ========== KONFIGURACJA PORTU UART ==========
  // Otwórz port UART na Raspberry Pi
  if (sc.beginSerial("/dev/serial0", 115200) < 0) {
    printf("Błąd: Nie udało się otworzyć portu UART /dev/serial0\n");
    printf("Sprawdź:\n");
    printf("1. Czy port jest dostępny: ls -la /dev/serial0\n");
    printf("2. Czy masz uprawnienia: sudo raspi-config -> Interface -> Serial\n");
    printf("3. Czy serwisy są wyłączone: sudo systemctl disable serial-getty@ttyS0.service\n");
    return 1;
  }

  printf("Port UART /dev/serial0 otwarty pomyślnie (115200 baud)\n\n");

  // ========== USTAWIENIE POCZĄTKOWE SERW ==========
  aktualizujSerwa();
  usleep_ms(500);

  // Ustawienie terminalu na tryb interaktywny
  set_raw_mode(STDIN_FILENO, 1);

  // ========== PĘTLA GŁÓWNA ==========
  int running = 1;
  char klawisz;
  ssize_t bytes_read;

  while (running) {
    // Nieblokujący odczyt z stdin
    bytes_read = read(STDIN_FILENO, &klawisz, 1);
    
    if (bytes_read > 0) {
      klawisz = tolower(klawisz);

      switch (klawisz) {
        case 'w': posY += KROK; break;
        case 's': posY -= KROK; break;
        case 'a': posX -= KROK; break;
        case 'd': posX += KROK; break;
        case ' ': posX = 0; posY = 0; break;
        case 'p': prezentacja(); continue;
        case 'q': running = 0; break;
        default: continue;
      }

      // Nałóż ograniczenia na zmienne kątów
      if (posX < -90) posX = -90;
      if (posX > 90)  posX = 90;
      if (posY < -72) posY = -72;
      if (posY > 30)  posY = 30;

      aktualizujSerwa();
      
      printf("Pozycja -> X: %.1f | Y: %.1f\n", posX, posY);
    }

    // Mały sleep aby nie zajmować 100% CPU
    usleep_ms(50);
  }

  // ========== ZAMKNIĘCIE ==========
  set_raw_mode(STDIN_FILENO, 0);
  sc.closeSerial();
  printf("\nPort zamknięty. Do widzenia!\n");
  
  return 0;
}
