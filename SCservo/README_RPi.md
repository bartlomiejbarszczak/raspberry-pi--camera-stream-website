# Sterowanie serwami SCSCL na Raspberry Pi

## Przygotowanie Raspberry Pi

### 1. Włączenie portu UART

```bash
# Edytuj konfigurację
sudo raspi-config

# Przejdź do: Interface Options -> Serial Port
# Nie pytaj o login shell przez serial: NO
# Włącz interfejs serial: YES
```

Alternatywnie ręcznie edytuj `/boot/firmware/config.txt`:
```bash
sudo nano /boot/firmware/config.txt

# Dodaj lub zmień:
enable_uart=1
```

### 2. Wyłączenie usług zajmujących UART

```bash
# Wyłącz getty na porcie serial
sudo systemctl disable serial-getty@ttyAMA0.service
sudo systemctl disable serial-getty@ttyS0.service

# Sprawdzenie dostępu
ls -la /dev/serial0
# Powinno wyświetlić: /dev/serial0 -> ttyAMA0

# Czasami chwila wymagane uprawnienia
sudo usermod -a -G dialout $USER
```

### 3. Weryfikacja portu UART

```bash
# Sprawdź czy port istnieje
ls -la /dev/serial*

# Monitor portu (Ctrl+C aby wyjść)
sudo minicom -b 115200 -o -D /dev/serial0

# Lub:
cat /dev/serial0
```

## Kompilacja i uruchomienie

### Na Raspberry Pi:

```bash
# Przejdź do folderu z kodami
cd /path/to/SCServo/src

# Kompilacja
make clean
make

# Uruchomienie (wymaga sudo dla dostępu do UART)
sudo ./servo_control
```

### Cross-kompilacja (na PC dla RPi):

```bash
# Zainstaluj cross-compiler dla ARM
sudo apt install g++-arm-linux-gnueabihf

# Kompilacja
arm-linux-gnueabihf-g++ -std=c++11 -O2 -Wall -o servo_control \
  main_rpi.cpp SCS.cpp SCSerial.cpp SCSCL.cpp -lm

# Prześlij na Raspberry Pi
scp servo_control pi@192.168.1.100:~/
scp Makefile pi@192.168.1.100:~/

# Na RPi uruchom
ssh pi@192.168.1.100
sudo ./servo_control
```

## Sterowanie

```
W / S -> Oś Y (Góra/Dół)
A / D -> Oś X (Lewo/Prawo)
Spacja -> Powrót do środka
P -> Prezentacja
Q -> Wyjście
```

## Schemat podłączenia

```
Raspberry Pi                  Konwerter UART (TTL/RS485)    Serwa
─────────────────────────────────────────────────────────────────
GPIO TX (Pin 8, GPIO14) ───→ RX                              ─────
GPIO RX (Pin 10, GPIO15) ←── TX                              ─────
GND (Pin 6) ────────────────→ GND                            ─────
                                                  GND         Power
                                                  ─────       ─────
                                              (jeśli RS485)
```

## Rozwiązywanie problemów

### Błąd: "Nie udało się otworzyć portu UART"
```bash
# Sprawdź uprawnienia
sudo ls -la /dev/serial0

# Uruchom z sudo:
sudo ./servo_control
```

### Błąd: "Permission denied"
```bash
# Dodaj użytkownika do grupy dialout
sudo usermod -a -G dialout $USER

# Wyloguj się i zaloguj ponownie, lub:
newgrp dialout
```

### Serwa nie reagują
1. Sprawdź podłączenie przewodów RX/TX
2. Sprawdź baudrate (115200) 
3. Przetestuj:
   ```bash
   stty -F /dev/serial0 115200 raw
   echo "test" > /dev/serial0
   ```

### Monitor portu w real-time
```bash
sudo cat /dev/serial0 | hexdump -C
```

## Wersja z debugowaniem

Aby włączyć debugowanie, odkomentuj w `main_rpi.cpp`:
```cpp
// Dodaj w SCSerial.cpp:
if (bytes_written < 0) {
  perror("Błąd zapisu");
}
```

## API Biblioteki

```cpp
// Inicjalizacja
SCSCL sc;
sc.beginSerial("/dev/serial0", 115200);  // Otwórz port

// Sterowanie
sc.WritePos(ID, pozycja, czas, prędkość);  // Przesuń servo
sc.EnableTorque(ID, 1);                     // Włącz/wyłącz silnik
sc.ReadPos(ID);                             // Odczytaj pozycję

// Zamknięcie
sc.closeSerial();
```

## Parametry WritePos

```cpp
sc.WritePos(ID, position, time, speed);

// ID: numer serwa (1-253)
// position: pozycja w jednostkach (deg2sig)
// time: czas wykonania w ms (0 = max prędkość)
// speed: prędkość w jednostkach (1-1023)
```
