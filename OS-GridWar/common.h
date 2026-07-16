/* * common.h - Shared Definitions & IPC Structure
 * * REFERENCES:
 * - [Week 8.pdf]: Shared Memory creation (shm_open, mmap)
 * - [Week 5.pdf]: Mutex synchronization primitives
 * - [Week 9_10.pdf]: Sockets & Networking
 */

#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>      // [Week 1.pdf] Standard I/O
#include <stdlib.h>     // [Week 1.pdf] Standard Lib
#include <unistd.h>     // [Week 3.pdf] fork, sleep, close
#include <pthread.h>    // [Week 4.pdf] POSIX Threads
#include <semaphore.h>  // [Week 6.pdf] Semaphores
#include <sys/mman.h>   // [Week 8.pdf] Shared Memory
#include <sys/stat.h>   // [Week 8.pdf] File modes
#include <fcntl.h>      // [Week 8.pdf] File control
#include <string.h>     // [Week 1.pdf] String ops
#include <time.h>       // [Week 1.pdf] Time functions
#include <errno.h>      // [Week 1.pdf] Error numbers

// --- MISSING HEADERS ADDED HERE ---
#include <sys/types.h>  // [Week 9_10.pdf] System data types
#include <sys/socket.h> // [Week 9_10.pdf] Socket definitions
#include <netinet/in.h> // [Week 9_10.pdf] Internet address family
#include <arpa/inet.h>  // [Week 9_10.pdf] IP address conversion
#include <sys/wait.h>   // [Added] For waitpid

// --- CONSTANTS ---
#define MIN_PLAYERS 3
#define MAX_PLAYERS 5
#define GRID_SIZE 6
#define SHM_NAME "/gridwar_shm"     
#define PORT 8080                   
#define LOG_FILE "game.log"         
#define SCORES_FILE "scores.txt"    

// Player Status Flags
#define STATUS_EMPTY 0
#define STATUS_CONNECTED 1
#define STATUS_ACTIVE 2

// --- SHARED MEMORY STRUCTURE ---
typedef struct {
    // --- SYNCHRONIZATION PRIMITIVES ---
    pthread_mutex_t board_mutex;    
    pthread_mutex_t log_mutex;      
    pthread_mutex_t turn_mutex;     
    pthread_cond_t turn_cond;       
    sem_t player_slots;

    // --- GAME STATE ---
    char board[GRID_SIZE][GRID_SIZE];
    int current_player_index;       
    int players_connected;
    int game_active;
    int winner_id;                  

    // --- PLAYER DATA ---
    struct PlayerInfo {
        int id;
        pid_t pid;                  
        char name[32];
        int wins;                   
        int status;
        char symbol;                
    } players[MAX_PLAYERS];

    // --- LOGGER QUEUE ---
    char log_buffer[100][256];
    int log_head;
    int log_tail;
    int log_count;

} SharedMemory;

// --- NETWORK PACKET ---
typedef struct {
    int type;                       // 1=LOGIN, 2=MOVE, 3=UPDATE, 4=WAIT, 5=GAMEOVER
    int player_id;
    int row;
    int col;
    char message[256];
    char board_snapshot[GRID_SIZE][GRID_SIZE];
} GamePacket;

#endif // COMMON_H