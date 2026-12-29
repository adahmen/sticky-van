CXX ?= clang++
CC ?= clang
# Dieselbe mbedtls wie auf dem Gerät (AES), aus ESP-IDF.
IDF_PATH ?= $(HOME)/esp/esp-idf
MBEDTLS = $(IDF_PATH)/components/mbedtls/mbedtls
CXXFLAGS = -std=c++17 -Wall -Wextra -Werror -O1 -I../core -isystem $(MBEDTLS)/include
CFLAGS = -std=c11 -Wall -Wextra -Werror -O1 -isystem $(MBEDTLS)/include
OUT = build
SRC = $(wildcard ../core/*/*.cpp)
# aesni.c braucht es auf x86, aesce.c auf ARM; die jeweils andere Datei ist leer.
OBJ = $(OUT)/qrcodegen.o $(OUT)/aes.o $(OUT)/aesce.o $(OUT)/aesni.o $(OUT)/platform_util.o
HEADERS = $(wildcard ../core/*/*.h ../core/*/*/*.h ../core/*.h)

test: $(OUT)/tests
	$(OUT)/tests

render: $(OUT)/render
	mkdir -p $(OUT)/png && $(OUT)/render $(OUT)/png

# Die Bilder für README und Anleitung.
BILDER = uebersicht uebersicht-nicht-konfiguriert einstellungen gas-liste wasser-detail \
         batterien verlauf-gas uhr

bilder: render
	mkdir -p ../docs/bilder
	cp $(BILDER:%=$(OUT)/png/%.png) ../docs/bilder/

$(OUT)/tests: tests.cpp history_tests.cpp radio_tests.cpp link_tests.cpp zone_tests.cpp standard_tests.cpp check.h $(SRC) $(OBJ) $(HEADERS)
	mkdir -p $(OUT) && $(CXX) $(CXXFLAGS) -o $@ tests.cpp history_tests.cpp radio_tests.cpp link_tests.cpp zone_tests.cpp standard_tests.cpp $(SRC) $(OBJ)

$(OUT)/render: ../tools/render/main.cpp $(SRC) $(OBJ) $(HEADERS)
	mkdir -p $(OUT) && $(CXX) $(CXXFLAGS) -o $@ ../tools/render/main.cpp $(SRC) $(OBJ) -lz

$(OUT)/qrcodegen.o: ../core/third_party/qrcodegen/qrcodegen.c
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -c -o $@ $<

$(OUT)/%.o: $(MBEDTLS)/library/%.c
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf $(OUT)

.PHONY: test render bilder clean
