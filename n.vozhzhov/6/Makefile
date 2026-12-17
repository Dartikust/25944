CC = gcc
CFLAGS = -O2 -std=c99
TARGET = alarm
SRC = alarm.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET)

.PHONY: all clean