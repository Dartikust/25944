CC = gcc
CFLAGS = -O2 -std=gnu99 -Wall
TARGET = alarm2
SRC = alarm2.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET)

.PHONY: all clean