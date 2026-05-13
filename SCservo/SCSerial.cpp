/*
 * SCSerial.cpp
 * FIT serial servo hardware interface layer program
 * Raspberry Pi UART version
 */

#include "SCSerial.h"

SCSerial::SCSerial()
{
	IOTimeOut = 100;
	serial_port = -1;
	Err = 0;
}

SCSerial::SCSerial(u8 End):SCS(End)
{
	IOTimeOut = 100;
	serial_port = -1;
	Err = 0;
}

SCSerial::SCSerial(u8 End, u8 Level):SCS(End, Level)
{
	IOTimeOut = 100;
	serial_port = -1;
	Err = 0;
}

// Inicjalizacja portu UART
int SCSerial::beginSerial(const char *port_name, int baudrate)
{
	// Otwarcie portu szeregowego
	serial_port = open(port_name, O_RDWR | O_NOCTTY);

	if (serial_port < 0) {
		Err = errno;
		return -1;
	}

	// Konfiguracja struktury termios
	struct termios tty;

	if(tcgetattr(serial_port, &tty) != 0) {
		Err = errno;
		close(serial_port);
		serial_port = -1;
		return -1;
	}

	// Ustawienie prędkości transmisji
	speed_t speed;
	switch(baudrate) {
		case 9600:   speed = B9600;   break;
		case 19200:  speed = B19200;  break;
		case 38400:  speed = B38400;  break;
		case 57600:  speed = B57600;  break;
		case 115200: speed = B115200; break;
		default:     speed = B9600;   break;
	}
	
	cfsetispeed(&tty, speed);     // Prędkość wejściowa
	cfsetospeed(&tty, speed);     // Prędkość wyjściowa

	tty.c_cflag &= ~PARENB;        // Brak parzystości
	tty.c_cflag &= ~CSTOPB;        // 1 bit stopu
	tty.c_cflag &= ~CSIZE;         // Czyszczenie maski rozmiaru bitów
	tty.c_cflag |= CS8;            // 8 bitów danych
	tty.c_cflag &= ~CRTSCTS;       // Wyłączenie sprzętowej kontroli przepływu
	tty.c_cflag |= CREAD | CLOCAL; // Włączenie odbiornika i trybu lokalnego

	// Tryb niekanoniczny (surowe dane)
	tty.c_lflag &= ~ICANON;
	tty.c_lflag &= ~ECHO;          // Wyłączenie echa
	tty.c_lflag &= ~ISIG;          // Wyłączenie interpretacji znaków sterujących

	// Timeouty (VMIN = 0, VTIME = 10 oznacza czekanie do 1s na dane)
	tty.c_cc[VTIME] = (IOTimeOut / 100); // Konwersja ms na 100ms
	tty.c_cc[VMIN] = 0;

	// Zastosowanie ustawień
	if (tcsetattr(serial_port, TCSANOW, &tty) != 0) {
		Err = errno;
		close(serial_port);
		serial_port = -1;
		return -1;
	}

	return serial_port;
}

// Zamknięcie portu
int SCSerial::closeSerial()
{
	if (serial_port >= 0) {
		close(serial_port);
		serial_port = -1;
	}
	return 0;
}

int SCSerial::readSCS(unsigned char *nDat, int nLen)
{
	if (serial_port < 0) {
		Err = -1;
		return 0;
	}

	int Size = 0;
	int bytes_read;
	struct timespec t_begin, t_current;
	unsigned long elapsed_ms;

	// Pobranie czasu początkowego
	clock_gettime(CLOCK_MONOTONIC, &t_begin);

	while(1){
		bytes_read = read(serial_port, &nDat[Size], 1);
		
		if(bytes_read > 0){
			Size++;
			// Zresetuj licznik czasu na nowe dane
			clock_gettime(CLOCK_MONOTONIC, &t_begin);
		}
		
		if(Size >= nLen){
			break;
		}
		
		// Sprawdzenie timeoutu
		clock_gettime(CLOCK_MONOTONIC, &t_current);
		elapsed_ms = (t_current.tv_sec - t_begin.tv_sec) * 1000 +
					 (t_current.tv_nsec - t_begin.tv_nsec) / 1000000;
		
		if(elapsed_ms > IOTimeOut){
			break;
		}
		
		usleep(1000); // 1ms sleep
	}
	
	return Size;
}

int SCSerial::writeSCS(unsigned char *nDat, int nLen)
{
	if(nDat == NULL || serial_port < 0){
		Err = -1;
		return 0;
	}
	
	int bytes_written = write(serial_port, nDat, nLen);
	if (bytes_written < 0) {
		Err = errno;
		return 0;
	}
	
	Err = 0;
	return bytes_written;
}

int SCSerial::writeSCS(unsigned char bDat)
{
	if(serial_port < 0){
		Err = -1;
		return 0;
	}
	
	int bytes_written = write(serial_port, &bDat, 1);
	if (bytes_written < 0) {
		Err = errno;
		return 0;
	}
	
	Err = 0;
	return bytes_written;
}

void SCSerial::rFlushSCS()
{
	if (serial_port >= 0) {
		unsigned char dummy;
		// Przyczyszczenie bufora odbierającego
		while(read(serial_port, &dummy, 1) > 0);
	}
}

void SCSerial::wFlushSCS()
{
	if (serial_port >= 0) {
		// Opróżnienie bufora wysyłającego
		tcdrain(serial_port);
	}
}