# GridWar — Concurrent Networked Board Game

**Course:** CSN6214 — Operating Systems (TT07)
**Group 5**

## Overview

GridWar is a multiplayer text-based board game implemented in C, built using a hybrid
concurrency model that combines multiprocessing and multithreading. The project applies
core Operating Systems concepts: process management, thread management, shared memory,
synchronization, and TCP socket programming.

Players connect to a central server which manages game rules, turn scheduling, logging,
and score persistence.

## Features

- TCP client-server communication
- Hybrid concurrency: `fork()` per client + POSIX threads for scheduling/logging
- Shared game state via POSIX shared memory (`shm_open`, `mmap`)
- Synchronization using process-shared mutexes, condition variables, and semaphores
- Round Robin turn scheduling
- Thread-safe concurrent logging
- Persistent player scores

## Project Structure

```
.
├── server.c     # Server: socket setup, forking, scheduler & logger threads
├── client.c     # Client: connects, renders board, sends moves
├── common.h     # Shared structs (SharedMemory, GamePacket) & constants
├── Makefile     # Build rules
└── README.md
```

## Build

```bash
make
```

This compiles both `server` and `client` binaries.

## Run

Start the server first:

```bash
./server
```

Then, in separate terminals, connect each client with a player name:

```bash
./client <your_name>
```

Minimum 3 players are required to start a game (max 5).

## Clean

```bash
make clean
```

Removes binaries, `game.log`, and `scores.txt`.

## Technologies

- C
- Linux
- TCP/IP Sockets
- POSIX Threads (pthreads)
- ## Skills Demonstrated

- Operating Systems
- Concurrent Programming
- Client-Server Architecture
- Socket Programming
- Process & Thread Synchronization
- POSIX APIs
- C Programming
- POSIX Shared Memory
- Mutexes, Condition Variables, Semaphores
