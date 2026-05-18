// g++ servo_daemon.cpp -o servo_daemon -lpthread -I./SCservo SCservo/*.cpp


#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <cmath>
#include <string>
#include <thread>
#include <atomic>
#include <mutex>
#include <sys/socket.h>
#include <sys/un.h>
#include "SCSCL.h"

// ─────────────────────────────────────────────
//  Konfiguracja
// ─────────────────────────────────────────────
#define SOCKET_PATH     "/tmp/servo.sock"
#define SERIAL_PORT     "/dev/serial0"
#define SERIAL_BAUD     115200
#define ID_X            2
#define ID_Y            1
#define MOVE_INTERVAL   50          // ms między krokami przy trzymaniu przycisku
#define SERVO_SPEED_FAST 800        // prędkość serw przy prezentacji

// ─────────────────────────────────────────────
//  Stan globalny
// ─────────────────────────────────────────────
SCSCL sc;

float posX = 0.0f;
float posY = 0.0f;
std::mutex pos_mutex;

// Konfigurowalne parametry (domyślne wartości)
std::atomic<float> servo_step{5.0f};   // KROK - krok przesunięcia
std::atomic<int>   servo_speed{1500};  // prędkość serw przy normalnym ruchu

// '\0' = stój, 'w'/'s'/'a'/'d' = kierunek
std::atomic<char>  current_dir{'\0'};

// true podczas prezentacji — blokuje ruch z przycisków
std::atomic<bool>  busy{false};

// false = zakończ wątek ruchu
std::atomic<bool>  running{true};

// ─────────────────────────────────────────────
//  Pomocnicze
// ─────────────────────────────────────────────
int deg2sig(float deg, int id) {
    if (id == ID_Y) return (int)round(540 + (deg * (1023.0f / 300.0f)));
    if (id == ID_X) return (int)round(475 + (deg * (1023.0f / 300.0f)));
    return 512;
}

void applyLimits() {
    if (posX < -90.0f) posX = -90.0f;
    if (posX >  90.0f) posX =  90.0f;
    if (posY < -72.0f) posY = -72.0f;
    if (posY >  30.0f) posY =  30.0f;
}

// Przesuń serwa do aktualnych posX/posY (zakłada że mutex jest już wzięty)
void flushServos(int speed) {
    sc.WritePos(ID_X, deg2sig(posX, ID_X), 0, speed);
    sc.WritePos(ID_Y, deg2sig(posY, ID_Y), 0, speed);
}

// Ustaw pozycję + poczekaj (używane w prezentacji, poza mutexem)
void moveTo(float x, float y, int wait_ms) {
    {
        std::lock_guard<std::mutex> lock(pos_mutex);
        posX = x;
        posY = y;
        flushServos(SERVO_SPEED_FAST);
    }
    usleep(wait_ms * 1000);
}

// ─────────────────────────────────────────────
//  Wątek ciągłego ruchu
// ─────────────────────────────────────────────
void moveLoop() {
    while (running) {
        char dir = current_dir.load();

        if (dir != '\0' && !busy) {
            std::lock_guard<std::mutex> lock(pos_mutex);
            float step = servo_step.load();
            int speed = servo_speed.load();

            switch (dir) {
                case 'w': posY += step; break;
                case 's': posY -= step; break;
                case 'a': posX -= step; break;
                case 'd': posX += step; break;
            }
            applyLimits();
            flushServos(speed);
        }

        usleep(MOVE_INTERVAL * 1000);
    }
}

// ─────────────────────────────────────────────
//  Prezentacja
// ─────────────────────────────────────────────
void prezentacja() {
    busy = true;
    current_dir = '\0';

    printf("[prezentacja] start\n");

    // 1. Centrum
    moveTo(0, 0, 1000);

    // 2. Oś X
    moveTo(-90,   0, 1200);
    moveTo( 90,   0, 1200);
    moveTo(  0,   0,  800);

    // 3. Oś Y
    moveTo(  0,  30,  800);
    moveTo(  0, -72, 1200);
    moveTo(  0,   0,  800);

    // 4. Narożniki
    moveTo(-90,  30, 1200);
    moveTo( 90,  30, 1200);
    moveTo( 90, -72, 1200);
    moveTo(-90, -72, 1200);

    // 5. Powrót
    moveTo(0, 0, 800);

    printf("[prezentacja] koniec\n");
    busy = false;
}

// ─────────────────────────────────────────────
//  Obsługa jednej komendy od klienta
// ─────────────────────────────────────────────
std::string handleCommand(const std::string& cmd) {
    if (cmd.substr(0, 6) == "start:") {
        char dir = cmd[6];
        if (dir == 'w' || dir == 's' || dir == 'a' || dir == 'd') {
            if (!busy) {
                current_dir = dir;
                return "ok";
            }
            return "busy";
        }
        return "err:bad_dir";
    }

    if (cmd == "stop") {
        current_dir = '\0';
        return "ok";
    }

    if (cmd == "center") {
        current_dir = '\0';
        if (!busy) {
            std::lock_guard<std::mutex> lock(pos_mutex);
            posX = 0; posY = 0;
            flushServos(servo_speed.load());
        }
        return "ok";
    }

    if (cmd == "prezentacja") {
        if (!busy) {
            // uruchamiamy w osobnym wątku żeby nie blokować socketa
            std::thread(prezentacja).detach();
            return "ok";
        }
        return "busy";
    }

    if (cmd == "status") {
        std::lock_guard<std::mutex> lock(pos_mutex);
        char buf[64];
        snprintf(buf, sizeof(buf), "x:%.1f y:%.1f busy:%d", posX, posY, (int)busy.load());
        return std::string(buf);
    }

    // set_step:X - ustawienie kroku serwa
    if (cmd.substr(0, 9) == "set_step:") {
        try {
            float value = std::stof(cmd.substr(9));
            if (value < 0.1f || value > 50.0f) {
                return "err:step_out_of_range";
            }
            servo_step = value;
            printf("[CONFIG] KROK ustawiony na %.2f\n", value);
            return "ok";
        } catch (...) {
            return "err:invalid_step_value";
        }
    }

    // set_speed:X - ustawienie prędkości serwa
    if (cmd.substr(0, 10) == "set_speed:") {
        try {
            int value = std::stoi(cmd.substr(10));
            if (value < 100 || value > 3000) {
                return "err:speed_out_of_range";
            }
            servo_speed = value;
            printf("[CONFIG] Prędkość ustawiona na %d\n", value);
            return "ok";
        } catch (...) {
            return "err:invalid_speed_value";
        }
    }

    return "err:unknown_cmd";
}

// ─────────────────────────────────────────────
//  Main
// ─────────────────────────────────────────────
int main() {
    // Inicjalizacja UART — raz na starcie
    if (sc.beginSerial(SERIAL_PORT, SERIAL_BAUD) < 0) {
        fprintf(stderr, "[ERR] Nie można otworzyć seriala %s\n", SERIAL_PORT);
        return 1;
    }
    printf("[OK] Serial otwarty: %s @ %d\n", SERIAL_PORT, SERIAL_BAUD);

    // Wyjedź do centrum
    {
        std::lock_guard<std::mutex> lock(pos_mutex);
        flushServos(servo_speed.load());
    }

    // Uruchom wątek ciągłego ruchu
    std::thread mover(moveLoop);

    // Utwórz Unix socket
    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) { perror("socket"); return 1; }

    struct sockaddr_un addr;
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    unlink(SOCKET_PATH);
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); return 1; }
    if (listen(server_fd, 8) < 0) { perror("listen"); return 1; }

    printf("[OK] Daemon nasłuchuje: %s\n", SOCKET_PATH);

    // Główna pętla — obsługa klientów
    while (true) {
        int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd < 0) continue;

        char buf[128] = {};
        ssize_t n = read(client_fd, buf, sizeof(buf) - 1);
        if (n > 0) {
            std::string cmd(buf, n);
            // usuń białe znaki z końca
            while (!cmd.empty() && (cmd.back() == '\n' || cmd.back() == '\r' || cmd.back() == ' '))
                cmd.pop_back();

            std::string resp = handleCommand(cmd);
            printf("[CMD] '%s' → '%s'\n", cmd.c_str(), resp.c_str());
            write(client_fd, resp.c_str(), resp.size());
        }
        close(client_fd);
    }

    // Cleanup (nieosiągalne, ale porządne)
    running = false;
    mover.join();
    close(server_fd);
    unlink(SOCKET_PATH);
    sc.closeSerial();
    return 0;
}