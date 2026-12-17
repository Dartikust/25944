all: task9_1 task9_2

task9_1: task9_1.c
	gcc -std=c99 -Wall -Wextra task9_1.c -o task9_1

task9_2: task9_2.c
	gcc -std=c99 -Wall -Wextra task9_2.c -o task9_2

clean:
	rm -f task9_1 task9_2

run: task9_2
	./task9_2 long.txt

run1: task9_1
	./task9_1 long.txt

run2: task9_2
	./task9_2 long.txt
