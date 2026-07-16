# Makefile for GridWar
# REFERENCES:
# - [project_v4.pdf] Sec 8.1: "Compile on Linux with gcc -pthread"
# - [Week 8.pdf]: -lrt flag is often required for shm_open on Linux

CC = gcc
CFLAGS = -Wall -pthread -g
LDFLAGS = -lrt

all: server client

server: server.c common.h
	$(CC) $(CFLAGS) server.c -o server $(LDFLAGS)

client: client.c common.h
	$(CC) $(CFLAGS) client.c -o client

clean:
	rm -f server client game.log scores.txt