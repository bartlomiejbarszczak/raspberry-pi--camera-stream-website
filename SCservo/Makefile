# Makefile do kompilacji na Raspberry Pi

CXX = g++
CXXFLAGS = -Wall -Wextra -std=c++11 -O2
LDFLAGS = -lm

# Pliki źródłowe
SOURCES = main_rpi.cpp SCS.cpp SCSerial.cpp SCSCL.cpp
OBJECTS = $(SOURCES:.cpp=.o)
TARGET = servo_control

# Cel: kompilacja
all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "✓ Program skompilowany: $(TARGET)"

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Cel: uruchomienie (wymaga sudo dla dostępu do UART)
run: $(TARGET)
	sudo ./$(TARGET)

# Cel: czyszczenie
clean:
	rm -f $(OBJECTS) $(TARGET)
	@echo "✓ Pliki obiektowe usunięte"

# Cel: pełne czyszczenie i rekompilacja
rebuild: clean all

.PHONY: all run clean rebuild
