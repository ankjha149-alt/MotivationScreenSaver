CXX      = x86_64-w64-mingw32-g++
WINDRES  = x86_64-w64-mingw32-windres
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -Iresources
LDFLAGS  ?= -s -municode -mwindows -static -static-libgcc -static-libstdc++ -lgdiplus -lcomctl32 -luser32 -lgdi32 -ladvapi32 -lshell32 -lole32

TARGET   := MotivationScreenSaver.scr
RES_OBJ  := build/resources.o

.PHONY: all clean zip

all: $(TARGET)

build:
	mkdir -p build

$(RES_OBJ): resources/resources.rc resources/resource.h resources/quotes.txt | build
	$(WINDRES) -Iresources resources/resources.rc -O coff -o $(RES_OBJ)

$(TARGET): src/main.cpp resources/resource.h $(RES_OBJ)
	$(CXX) $(CXXFLAGS) src/main.cpp $(RES_OBJ) -o $(TARGET) $(LDFLAGS)

zip: $(TARGET)
	rm -rf build/dist MotivationScreenSaver-2.5-Windows-x64.zip
	mkdir -p build/dist/MotivationScreenSaver-2.5-Windows-x64
	cp $(TARGET) INSTALL_WINDOWS.txt build/dist/MotivationScreenSaver-2.5-Windows-x64/
	cd build/dist && zip -r ../../MotivationScreenSaver-2.5-Windows-x64.zip MotivationScreenSaver-2.5-Windows-x64

clean:
	rm -rf build $(TARGET) MotivationScreenSaver-2.5-Windows-x64.zip
