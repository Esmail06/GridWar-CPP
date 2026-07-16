/*
 * client.c - TCP Game Client
 * * REFERENCES:
 * - [Week 9_10.pdf] Socket Communication (connect, read, write)
 */

#include "common.h"

void draw_board(char board[GRID_SIZE][GRID_SIZE]) {
    system("clear");
    printf("\n--- GRID WAR ---\n");
    printf("   0 1 2 3 4 5\n");
    printf("  -------------\n");
    for (int i = 0; i < GRID_SIZE; i++) {
        printf("%d |", i);
        for (int j = 0; j < GRID_SIZE; j++) {
            printf("%c|", board[i][j]);
        }
        printf("\n");
    }
    printf("  -------------\n");
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Usage: ./client <your_name>\n");
        return -1;
    }

    int sock = 0;
    struct sockaddr_in serv_addr;
    GamePacket pkt;

    // [Week 9_10.pdf] Create Socket
    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("Socket creation error");
        return -1;
    }

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);

    // [Week 9_10.pdf] Convert IP (Localhost)
    if (inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr) <= 0) {
        perror("Invalid Address");
        return -1;
    }

    // [Week 9_10.pdf] Connect
    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("Connection Failed");
        return -1;
    }

    // Send Handshake
    pkt.type = 1;
    strncpy(pkt.message, argv[1], 32);
    write(sock, &pkt, sizeof(pkt));
    
    printf("Connected as %s. Waiting for game start...\n", argv[1]);

    // Game Loop
    while (1) {
        // [Week 9_10.pdf] Blocking Read from Server
        int n = read(sock, &pkt, sizeof(pkt));
        if (n <= 0) {
            printf("Disconnected from server.\n");
            break;
        }

        draw_board(pkt.board_snapshot);

        if (pkt.type == 5) {
            printf("\nGAME OVER! Check logs for winner.\n");
            break;
        }
        else if (pkt.type == 4) {
            printf("\nWaiting for other players...\n");
        }
        else if (pkt.type == 2) {
            printf("\n---> YOUR TURN! <---\n");
            int r, c;
            printf("Row (0-5): ");
            scanf("%d", &r);
            printf("Col (0-5): ");
            scanf("%d", &c);
            
            pkt.row = r;
            pkt.col = c;
            pkt.type = 2;
            
            // Send Move
            write(sock, &pkt, sizeof(pkt));
        }
    }
    close(sock);
    return 0;
}