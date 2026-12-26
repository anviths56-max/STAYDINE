CC=gcc
CFLAGS=-Wall -Wextra -O2 -I/usr/include/postgresql
LIBS=-lpq -lcrypto

all: staydine_server

staydine_server: backend/server.c
	$(CC) $(CFLAGS) backend/server.c -o staydine_server $(LIBS)

run: staydine_server
	./staydine_server

clean:
	rm -f staydine_server
