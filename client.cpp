#include <iostream>
#include <fstream>
#include <cstring>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "protocol.h"

#define BUF 1024

using namespace std;

pthread_mutex_t outLock = PTHREAD_MUTEX_INITIALIZER;
bool promptDangling = false;

string name;
uint32_t lastSeq = 0;

void showPrompt() {
    pthread_mutex_lock(&outLock);
    cout << "You: ";
    cout.flush();
    promptDangling = true;
    pthread_mutex_unlock(&outLock);
}

void printIncoming(const string &text) {
    pthread_mutex_lock(&outLock);
    if (promptDangling) {
        cout << "\n";
        promptDangling = false;
    }
    cout << text << endl;
    pthread_mutex_unlock(&outLock);
}

void saveSeq() {
    ofstream f(name + ".seq");
    f << lastSeq;
}

void *recvThread(void *arg) {
    int fd = *(int *)arg;
    uint8_t type;
    uint32_t seq;
    string payload;

    while (recvFrame(fd, type, seq, payload)) {
        switch (type) {
        case JOIN_OK:
            printIncoming("Joined as " + name);
            break;
        case JOIN_ERR:
            printIncoming("Join refused: " + payload);
            exit(0);
        case HISTORY:
        case CHAT:
            if (seq <= lastSeq) break;
            lastSeq = seq;
            saveSeq();
            printIncoming("[" + to_string(seq) + "] " + payload);
            break;
        case HISTORY_END:
            printIncoming("End of history");
            break;
        case PEER_LIST:
            printIncoming("Active peers: " + payload);
            break;
        case PEER_JOINED:
            printIncoming(payload + " joined");
            break;
        case PEER_LEFT:
            printIncoming(payload + " left");
            break;
        }
        if (type != HISTORY && type != JOIN_OK) showPrompt();
    }
    printIncoming("[Server disconnected]");
    exit(0);
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        cout << "Usage: " << argv[0] << " <user_name>" << endl;
        return 1;
    }
    name = argv[1];

    ifstream f(name + ".seq");
    f >> lastSeq;

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { perror("socket"); exit(-1); }

    struct sockaddr_in servaddr;
    memset(&servaddr, 0, sizeof(servaddr));
    servaddr.sin_family = AF_INET;
    servaddr.sin_port = htons(PORT);
    inet_pton(AF_INET, "127.0.0.1", &servaddr.sin_addr);

    if (connect(fd, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0) {
        perror("connect"); exit(-1);
    }
    cout << "Connected to server. Commands: /list, /quit" << endl;

    sendFrame(fd, JOIN, lastSeq, name);

    pthread_t tid;
    pthread_create(&tid, NULL, recvThread, &fd);
    pthread_detach(tid);

    char line[BUF];
    while (fgets(line, BUF, stdin)) {
        line[strcspn(line, "\n")] = '\0';
        if (strcmp(line, "/quit") == 0) {
            sendFrame(fd, LEAVE, 0, "");
            break;
        } else if (strcmp(line, "/list") == 0) {
            sendFrame(fd, LIST_REQ, 0, "");
        } else if (line[0] != '\0') {
            sendFrame(fd, CHAT, 0, line);
        } else {
            showPrompt();
        }
    }

    close(fd);
    return 0;
}
