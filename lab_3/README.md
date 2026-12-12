Создать `Makefile`:

```
CC      = gcc
CFLAGS  = -O2 -Wall -Wextra -std=c11 -pthread
LDFLAGS = -pthread

all: server client

server: server.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

client: client.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -f server client

.PHONY: all clean
```

Для компиляции и запуска ввести:

```
make
./server
```
