/*
 * SCSerial.h
 * FIT serial servo hardware interface layer program
 */

#ifndef _SCSERIAL_H
#define _SCSERIAL_H

#include <stdio.h>
#include <string.h>
#include <fcntl.h>    // Kontrola plików (O_RDWR, O_NOCTTY)
#include <errno.h>    // Obsługa błędów
#include <termios.h>  // Struktura termios i funkcje kontroli portu
#include <unistd.h>   // write(), read(), close()
#include <time.h>     // czas dla timeoutów

#include "SCS.h"

class SCSerial : public SCS
{
public:
	SCSerial();
	SCSerial(u8 End);
	SCSerial(u8 End, u8 Level);

protected:
	virtual int writeSCS(unsigned char *nDat, int nLen); // Output nLen bytes
	virtual int readSCS(unsigned char *nDat, int nLen); // Input nLen bytes
	virtual int writeSCS(unsigned char bDat); // Output 1 byte
	virtual void rFlushSCS();
	virtual void wFlushSCS();
public:
	unsigned long int IOTimeOut; // Input and output timeout (ms)
	int serial_port; // Linux serial port file descriptor
	int Err;
	
	// Inicjalizacja portu UART na Raspberry Pi
	int beginSerial(const char *port_name, int baudrate);
	// Zamknięcie portu
	int closeSerial();
	
public:
	virtual int getErr(){  return Err;  }
};

#endif