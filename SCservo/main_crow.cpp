#include "crow_all.h" // Pobierz z github.com/CrowCpp/Crow
#include "SCSCL.h"
#include <cmath>
#include <mutex>

SCSCL sc;
std::mutex servo_mutex; // Ochrona dostępu do serw przed wieloma użytkownikami

// ... (Twoje funkcje deg2sig, ID_X, ID_Y pozostają bez zmian) ...
float posX = 0;
float posY = 0;
const float KROK = 5.0; // Zwiększyłem krok dla lepszej reakcji przez WWW

void aktualizujSerwa() {
    sc.WritePos(ID_X, deg2sig(posX, ID_X), 0, 500); // Zmniejszony czas przejazdu dla płynności
    sc.WritePos(ID_Y, deg2sig(posY, ID_Y), 0, 500);
}

int main(int argc, char* argv[]) {
    if (argc < 2) return 1; // Brak argumentu - wyjdź
    char klawisz = tolower(argv[1][0]);

    if (sc.beginSerial("/dev/serial0", 115200) < 0) return 1;


    crow::SimpleApp app;

    // Serwowanie strony głównej
    CROW_ROUTE(app, "/")([](){
        auto page = crow::mustache::load_text("index.html");
        return page;
    });

    // Endpoint sterujący
    CROW_ROUTE(app, "/move")
    ([&](const crow::request& req){
        std::lock_guard<std::mutex> lock(servo_mutex);
        char key = req.url_params.get("key")[0];
        
        if (key == 'w') posY += KROK;
        else if (key == 's') posY -= KROK;
        else if (key == 'a') posX -= KROK;
        else if (key == 'd') posX += KROK;
        else if (key == ' ') { posX = 0; posY = 0; }
        else if (key == 'p') { /* wywołaj funkcję prezentacja() */ }

        // Ograniczenia
        if (posX < -90) posX = -90; if (posX > 90) posX = 90;
        if (posY < -72) posY = -72; if (posY > 30) posY = 30;

        aktualizujSerwa();
        return crow::response(200, "OK");
    });

    app.port(8080).multithreaded().run();
}