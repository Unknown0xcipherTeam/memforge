CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -pedantic
TARGET := memforge_demo

all: $(TARGET)

$(TARGET): memforge.c memforge.h demo.c
	$(CC) $(CFLAGS) memforge.c demo.c -o $(TARGET)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) $(TARGET).exe

.PHONY: all run clean
