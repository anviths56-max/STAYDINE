CC=gcc
CFLAGS=-Wall -Wextra -O2
LIBS=-lsqlite3 -lcrypto

all: staydine_server

staydine_server: backend/server.c
	$(CC) $(CFLAGS) backend/server.c -o staydine_server $(LIBS)

run: staydine_server
	./staydine_server

clean:
	rm -f staydine_server staydine.db
