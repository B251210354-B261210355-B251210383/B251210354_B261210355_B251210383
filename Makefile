# İşletim Sistemleri Dönem Projesi - Üretici/Tüketici ve Kilitlenme Tespiti
#
#   make            -> projeyi derler, bin/uretici_tuketici oluşturur
#   make run        -> ödevdeki örnek yapılandırmayı (configs/ornek.txt) çalıştırır
#   make deney3     -> sadece 3. deneyi çalıştırır (60 sn)
#   make deneyler   -> 5 deneyin hepsini sırayla çalıştırır (~5 dk)
#   make clean      -> derleme çıktılarını siler

CC      := gcc
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -O2 -pthread \
           -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/common
LDFLAGS := -pthread

SRC := $(wildcard src/*.c) $(wildcard src/common/*.c)
OBJ := $(patsubst src/%.c,build/%.o,$(SRC))
DEP := $(OBJ:.o=.d)
BIN := bin/uretici_tuketici

.PHONY: all run deneyler clean

all: $(BIN)

$(BIN): $(OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

build/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(DEP)

run: $(BIN)
	./$(BIN) configs/ornek.txt -v

deney%: $(BIN)
	./scripts/deneyleri_calistir.sh $*

deneyler: $(BIN)
	./scripts/deneyleri_calistir.sh

clean:
	rm -rf build bin
