CC = gcc
CFLAGS = -O2 -Wall -Wextra -std=c99

all: line_editor

line_editor: line_editor.c
	$(CC) $(CFLAGS) line_editor.c -o line_editor

clean:
	rm -f line_editor

.PHONY: all clean