CXX = g++
CXXFLAGS = -Wall -Wextra -std=c++11 -O2 -I./SCservo
LDFLAGS = -lm

# Pliki źródłowe sterownika z podfolderu
SCS_DIR = SCservo
SCS_SOURCES = $(SCS_DIR)/SCS.cpp $(SCS_DIR)/SCSerial.cpp $(SCS_DIR)/SCSCL.cpp
SCS_OBJECTS = $(SCS_SOURCES:.cpp=.o)

# Twój główny plik sterujący dla Flaska
TARGET = servo_exec
MAIN_SOURCE = main.cpp
MAIN_OBJECT = main.o

all: $(TARGET)

$(TARGET): $(MAIN_OBJECT) $(SCS_OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "Exec successfully compiled: $(TARGET)"

# Kompilacja plików z podfolderu
$(SCS_DIR)/%.o: $(SCS_DIR)/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Kompilacja głównego pliku
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(MAIN_OBJECT) $(SCS_OBJECTS) $(TARGET) pos.txt
	@echo "Bin, exec files removed."

.PHONY: all clean
