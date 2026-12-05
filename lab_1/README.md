Чтобы запустить программу нужно использовать `Makefile`

```
CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c11

all: parent child

parent: parent.c
	$(CC) $(CFLAGS) -o parent parent.c

child: child.c
	$(CC) $(CFLAGS) -o child child.c

clean:
	rm -f parent child out1.txt out2.txt
```

Далее:
```
$ make
.\parent
```
