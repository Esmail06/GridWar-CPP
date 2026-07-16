/*
 * server.c - Hybrid Concurrent Server
 * * REFERENCES:
 * - [project_v4.pdf] Sec 3: Mandatory Concurrency Model (Hybrid)
 * - [Week 3.pdf] fork(), waitpid(), SIGCHLD
 * - [Week 4.pdf] pthread_create()
 * - [Week 9_10.pdf] Sockets (socket, bind, listen, accept)
 */

#include "common.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>

// Global Shared Memory Pointer
SharedMemory *shm; 

// --- FUNCTION PROTOTYPES ---
void setup_shared_memory();
void init_synchronization();
void load_scores();
void save_scores();
void *scheduler_thread(void *arg);
void *logger_thread(void *arg);
void handle_client(int client_sock, int player_idx);
void log_event(const char *msg);
int check_win(char symbol);
void cleanup_handler(int sig);
void reset_game_state();
void sigchld_handler(int sig);

// --- MAIN SERVER ENTRY ---
int main(int argc, char *argv[]) {
    
    // 1. Signal Handling
    // [project_v4.pdf] Sec 3.1: "Parent process must reap zombies"
    struct sigaction sa;
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART; // Restart interrupted system calls
    if (sigaction(SIGCHLD, &sa, NULL) == -1) {
        perror("sigaction");
        exit(1);
    }
    
    signal(SIGINT, cleanup_handler); // Handle Ctrl+C shutdown

    // 2. Initialize Shared Resources
    // [project_v4.pdf] Sec 6.1: Shared Memory Setup
    setup_shared_memory();
    
    // [project_v4.pdf] Sec 6.2: Synchronization Setup
    init_synchronization();
    
    // [project_v4.pdf] Sec 7.1: Load persistent scores
    load_scores();

    log_event("SERVER: System started. Shared Memory & Sync initialized.");
    printf("[SERVER] System Ready. Waiting for players...\n");

    // 3. Start Internal Threads (Hybrid Model Requirement)
    pthread_t tid_sched, tid_log;

    // [project_v4.pdf] Sec 5: "Dedicated scheduler thread"
    // [Week 4.pdf] Creating the scheduler thread
    if (pthread_create(&tid_sched, NULL, scheduler_thread, NULL) != 0) {
        perror("Failed to create Scheduler");
        exit(1);
    }

    // [project_v4.pdf] Sec 4: "Logger must run in its own thread"
    // [Week 4.pdf] Creating the logger thread
    if (pthread_create(&tid_log, NULL, logger_thread, NULL) != 0) {
        perror("Failed to create Logger");
        exit(1);
    }

    // 4. Networking Setup (TCP)
    // [Week 9_10.pdf] Standard Socket Setup
    int server_fd, client_fd;
    struct sockaddr_in address;
    int addrlen = sizeof(address);

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("Socket failed");
        exit(EXIT_FAILURE);
    }

    // Allow port reuse
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("Bind failed");
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd, MAX_PLAYERS) < 0) {
        perror("Listen failed");
        exit(EXIT_FAILURE);
    }

    // 5. Main Accept Loop (Process Management)
    while (1) {
        // [Week 9_10.pdf] Accept connection
        client_fd = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen);
        if (client_fd < 0) {
            perror("Accept error");
            continue;
        }

        log_event("SERVER: New TCP connection received.");
        printf("[SERVER] New connection.\n");

        // Find a slot in Shared Memory
        pthread_mutex_lock(&shm->board_mutex); // [Week 5.pdf] Critical Section
        int player_idx = -1;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (shm->players[i].status == STATUS_EMPTY) {
                player_idx = i;
                shm->players[i].status = STATUS_CONNECTED;
                shm->players_connected++;
                break;
            }
        }
        pthread_mutex_unlock(&shm->board_mutex);

        if (player_idx == -1) {
            printf("[SERVER] Server full. Rejecting.\n");
            close(client_fd);
            continue;
        }

        // [project_v4.pdf] Sec 3.1: "Server forks a child process to handle that player's session"
        // [Week 3.pdf] fork() call
        pid_t pid = fork();

        if (pid < 0) {
            perror("Fork failed");
            close(client_fd);
        } 
        else if (pid == 0) {
            // --- CHILD PROCESS ---
            // This process handles ONE client independently.
            close(server_fd); // Child doesn't need listener
            
            // Update PID in shared memory
            shm->players[player_idx].pid = getpid();
            
            handle_client(client_fd, player_idx);
            
            // Child exits when client disconnects
            exit(0);
        } 
        else {
            // --- PARENT PROCESS ---
            close(client_fd); // Parent doesn't need client socket
            // Loops back to accept next client
        }
    }
    return 0;
}

// ------------------------------------------------------------------
// MEMORY & SYNC SETUP
// ------------------------------------------------------------------

void setup_shared_memory() {

    int fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (fd == -1) { perror("shm_open failed"); exit(1); }

    ftruncate(fd, sizeof(SharedMemory));

    shm = (SharedMemory *)mmap(0, sizeof(SharedMemory), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shm == MAP_FAILED) { perror("mmap failed"); exit(1); }

    // Clear board
    memset(shm->board, ' ', sizeof(shm->board));
    shm->current_player_index = 0;
    shm->winner_id = -1;
    shm->log_head = 0;
    shm->log_tail = 0;
    shm->log_count = 0;
}

void init_synchronization() {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    
    // [project_v4.pdf] Sec 6.2: "Shared mutexes must be initialized with PTHREAD_PROCESS_SHARED"
    // [Week 5.pdf] Setting Process-Shared attribute
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);

    pthread_mutex_init(&shm->board_mutex, &attr);
    pthread_mutex_init(&shm->log_mutex, &attr);
    pthread_mutex_init(&shm->turn_mutex, &attr);

    pthread_condattr_t cattr;
    pthread_condattr_init(&cattr);
    pthread_condattr_setpshared(&cattr, PTHREAD_PROCESS_SHARED);
    pthread_cond_init(&shm->turn_cond, &cattr);
}

// ------------------------------------------------------------------
// SERVER THREADS (Scheduler & Logger)
// ------------------------------------------------------------------

/* * Scheduler Thread
 * [project_v4.pdf] Sec 5: Dedicated thread to maintain turn order 
 */
void *scheduler_thread(void *arg) {
    while (1) {
        usleep(200000); // Check every 200ms
        
        pthread_mutex_lock(&shm->turn_mutex);
        
        if (shm->players_connected < MIN_PLAYERS) {
            pthread_mutex_unlock(&shm->turn_mutex);
            continue;
        }

        int curr = shm->current_player_index;
        
        // Skip players who are not ACTIVE (e.g., disconnected or not ready)
        // [project_v4.pdf] Sec 5: "Scheduler must skip disconnected players"
        if (shm->players[curr].status != STATUS_ACTIVE) {
            int next = (curr + 1) % MAX_PLAYERS;
            int attempts = 0;
            
            // Find next active player
            while (shm->players[next].status != STATUS_ACTIVE && attempts < MAX_PLAYERS) {
                next = (next + 1) % MAX_PLAYERS;
                attempts++;
            }
            
            if (attempts < MAX_PLAYERS) {
                shm->current_player_index = next;
                char msg[64];
                sprintf(msg, "SCHEDULER: Turn passed to Player %d", next);
                log_event(msg);
                
                // [Week 7.pdf] Broadcast change to all waiting threads/processes
                pthread_cond_broadcast(&shm->turn_cond);
            }
        }
        pthread_mutex_unlock(&shm->turn_mutex);
    }
    return NULL;
}

/* * Logger Thread
 * [project_v4.pdf] Sec 4: "Logger must run in its own thread... non-blocking" 
 */
void *logger_thread(void *arg) {
    FILE *fp = fopen(LOG_FILE, "a"); // Append mode
    if (!fp) { perror("Logger file error"); return NULL; }

    while (1) {
        pthread_mutex_lock(&shm->log_mutex);
        
        if (shm->log_count > 0) {
            // Read from circular buffer
            char *msg = shm->log_buffer[shm->log_tail];
            
            // Write to disk
            fprintf(fp, "[%ld] %s\n", time(NULL), msg);
            fflush(fp); // Ensure write
            
            // Update pointers
            shm->log_tail = (shm->log_tail + 1) % 100;
            shm->log_count--;
        }
        
        pthread_mutex_unlock(&shm->log_mutex);
        usleep(50000); // Prevent CPU spin
    }
    fclose(fp);
    return NULL;
}

void log_event(const char *msg) {
    pthread_mutex_lock(&shm->log_mutex);
    if (shm->log_count < 100) {
        strncpy(shm->log_buffer[shm->log_head], msg, 255);
        shm->log_head = (shm->log_head + 1) % 100;
        shm->log_count++;
    }
    pthread_mutex_unlock(&shm->log_mutex);
}

// ------------------------------------------------------------------
// CHILD PROCESS LOGIC
// ------------------------------------------------------------------

void handle_client(int client_sock, int player_idx) {
    GamePacket pkt;
    char buffer[512];
    int n;

    // 1. Receive Name (Handshake)
    n = read(client_sock, &pkt, sizeof(pkt));
    if (n > 0) {
        pthread_mutex_lock(&shm->board_mutex);
        
        strncpy(shm->players[player_idx].name, pkt.message, 32);
        shm->players[player_idx].status = STATUS_ACTIVE;
        
        // Assign symbols: X, O, #, @, $
        char symbols[] = {'X', 'O', '#', '@', '$'};
        shm->players[player_idx].symbol = symbols[player_idx];
        
        sprintf(buffer, "PLAYER JOIN: %s (ID %d) assigned symbol '%c'", 
                pkt.message, player_idx, symbols[player_idx]);
        log_event(buffer);
        
        pthread_mutex_unlock(&shm->board_mutex);
    }

    // 2. Game Loop
    while (1) {
        // Prepare Update Packet
        pthread_mutex_lock(&shm->board_mutex);
        memcpy(pkt.board_snapshot, shm->board, sizeof(shm->board));
        
        pthread_mutex_lock(&shm->turn_mutex);
        int is_turn = (shm->current_player_index == player_idx);
        pthread_mutex_unlock(&shm->turn_mutex);

        if (shm->winner_id != -1) pkt.type = 5; // Game Over
        else if (is_turn) pkt.type = 2;         // Your Turn
        else pkt.type = 4;                      // Wait
        
        pthread_mutex_unlock(&shm->board_mutex);

        // Send to Client
        if (write(client_sock, &pkt, sizeof(pkt)) <= 0) break;

        if (pkt.type == 5) break; // End loop if game over

        if (pkt.type == 4) {
            sleep(1); // Polling wait (simple impl)
            continue;
        }

        // Wait for Client Move
        n = read(client_sock, &pkt, sizeof(pkt));
        if (n <= 0) break; // Disconnected

        if (pkt.type == 2) { // Client sent a move
            int r = pkt.row;
            int c = pkt.col;

            pthread_mutex_lock(&shm->board_mutex);
            // Validate Move [project_v4.pdf] Sec 2: Server-enforced rules
            if (r >= 0 && r < GRID_SIZE && c >= 0 && c < GRID_SIZE && shm->board[r][c] == ' ') {
                
                shm->board[r][c] = shm->players[player_idx].symbol;
                sprintf(buffer, "MOVE: %s placed at (%d, %d)", shm->players[player_idx].name, r, c);
                log_event(buffer);

                // Check Win
                if (check_win(shm->players[player_idx].symbol)) {
                    shm->winner_id = player_idx;
                    shm->players[player_idx].wins++;
                    
                    sprintf(buffer, "WINNER: %s has won the game!", shm->players[player_idx].name);
                    log_event(buffer);
                    
                    save_scores(); // [project_v4.pdf] Sec 7: Persist immediately
                    
                    pthread_mutex_unlock(&shm->board_mutex);
                    reset_game_state();
                    goto skip_unlock;
                } else {
                    // Advance Turn
                    pthread_mutex_lock(&shm->turn_mutex);
                    shm->current_player_index = (shm->current_player_index + 1) % MAX_PLAYERS;
                    pthread_mutex_unlock(&shm->turn_mutex);
                }
            }
            pthread_mutex_unlock(&shm->board_mutex);
            skip_unlock:;
        }
    }

    // Cleanup on disconnect
    pthread_mutex_lock(&shm->board_mutex);
    shm->players[player_idx].status = STATUS_CONNECTED; // Downgrade status or remove
    log_event("PLAYER DISCONNECT: Client session ended.");
    pthread_mutex_unlock(&shm->board_mutex);

    close(client_sock);
}

// Simple 4-in-a-row Win Check
int check_win(char s) {
    // Horizontal & Vertical
    for (int i=0; i<GRID_SIZE; i++) {
        for (int j=0; j<GRID_SIZE-3; j++) {
            if (shm->board[i][j]==s && shm->board[i][j+1]==s && 
                shm->board[i][j+2]==s && shm->board[i][j+3]==s) return 1;
            
            if (shm->board[j][i]==s && shm->board[j+1][i]==s && 
                shm->board[j+2][i]==s && shm->board[j+3][i]==s) return 1;
        }
    }
    return 0;
}

// ------------------------------------------------------------------
// PERSISTENCE
// ------------------------------------------------------------------

void load_scores() {
    FILE *fp = fopen(SCORES_FILE, "r");
    if (!fp) return;
    
    // [project_v4.pdf] Sec 7: Load into shared memory
    char name[32];
    int wins;
    int i = 0;
    while(fscanf(fp, "%s %d", name, &wins) != EOF && i < MAX_PLAYERS) {
        // Load into the player slot but keep status EMPTY so valid players can overwrite if needed
        // Ideally, we'd match names on connect, but for now we essentially cache the history.
        strncpy(shm->players[i].name, name, 32);
        shm->players[i].wins = wins;
        // Ensure status is EMPTY so the slot can be used
        shm->players[i].status = STATUS_EMPTY;
        i++;
    }
    printf("[PERSISTENCE] Restored %d records from disk.\n", i);
    fclose(fp);
}

void save_scores() {
    FILE *fp = fopen(SCORES_FILE, "w");
    if (!fp) return;
    
    // [project_v4.pdf] Sec 7: Write from shared memory to disk
    for(int i=0; i<MAX_PLAYERS; i++) {
        // Save if the slot has a name, even if currently disconnected (STATUS_EMPTY)
        // This ensures historical data is preserved unless overwritten by a new session.
        if (strlen(shm->players[i].name) > 0) {
            fprintf(fp, "%s %d\n", shm->players[i].name, shm->players[i].wins);
        }
    }
    fclose(fp);
}

void cleanup_handler(int sig) {
    printf("\n[SERVER] Shutting down. Saving scores and unlinking SHM.\n");
    save_scores();
    shm_unlink(SHM_NAME); // [Week 8.pdf] Clean up shared memory
    exit(0);
}

void reset_game_state() {
    pthread_mutex_lock(&shm->board_mutex);
    
    // Reset Board
    memset(shm->board, ' ', sizeof(shm->board));
    
    // Reset Game State Variables
    shm->winner_id = -1;
    shm->current_player_index = 0;
    
    log_event("Game Reset: Board cleared, winner reset, new game ready.");
    
    pthread_mutex_unlock(&shm->board_mutex);
}

void sigchld_handler(int sig) {
    // [project_v4.pdf] Sec 3.1: "Parent process must reap zombies"
    // Use waitpid with WNOHANG to reap all dead children without blocking
    int status;
    while (waitpid(-1, &status, WNOHANG) > 0);
}