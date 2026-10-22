#include <iostream>
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>
#include <unistd.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "protocol.h"

#define MAX_CLIENTS 20

using namespace std;

struct ClientInfo {
    int fd;
    string name;
    bool active;
};

ClientInfo clients[MAX_CLIENTS];
vector<string> history;
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

void broadcast(uint8_t type, uint32_t seq, const string &payload, int skipIdx) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && i != skipIdx) {
            sendFrame(clients[i].fd, type, seq, payload);
        }
    }
}

void *clientThread(void *arg) {
    int fd = *(int *)arg;
    delete (int *)arg;

    uint8_t type;
    uint32_t lastSeq;
    string name;
    if (!recvFrame(fd, type, lastSeq, name) || type != JOIN || name.empty()) {
        close(fd);
        return NULL;
    }

    pthread_mutex_lock(&lock);
    int idx = -1;
    bool taken = false;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && clients[i].name == name) taken = true;
        if (!clients[i].active && idx == -1) idx = i;
    }
    if (taken || idx == -1) {
        sendFrame(fd, JOIN_ERR, 0, taken ? "User name already in use" : "Chat room full");
        pthread_mutex_unlock(&lock);
        close(fd);
        return NULL;
    }

    sendFrame(fd, JOIN_OK, history.size(), "");
    for (uint32_t s = lastSeq + 1; s <= history.size(); s++) {
        sendFrame(fd, HISTORY, s, history[s - 1]);
    }
    sendFrame(fd, HISTORY_END, history.size(), "");

    clients[idx].fd = fd;
    clients[idx].name = name;
    clients[idx].active = true;
    broadcast(PEER_JOINED, 0, name, idx);
    pthread_mutex_unlock(&lock);

    cout << "[" << name << " joined, last seen seq " << lastSeq << "]" << endl;

    uint32_t seq;
    string payload;
    while (recvFrame(fd, type, seq, payload)) {
        if (type == CHAT) {
            pthread_mutex_lock(&lock);
            string line = name + ": " + payload;
            history.push_back(line);
            uint32_t s = history.size();
            broadcast(CHAT, s, line, -1);
            pthread_mutex_unlock(&lock);
            cout << "[" << s << "] " << line << endl;
        } else if (type == LIST_REQ) {
            pthread_mutex_lock(&lock);
            string list;
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i].active) {
                    if (!list.empty()) list += ",";
                    list += clients[i].name;
                }
            }
            sendFrame(fd, PEER_LIST, 0, list);
            pthread_mutex_unlock(&lock);
        } else if (type == LEAVE) {
            break;
        }
    }

    pthread_mutex_lock(&lock);
    clients[idx].active = false;
    close(fd);
    broadcast(PEER_LEFT, 0, name, -1);
    pthread_mutex_unlock(&lock);

    cout << "[" << name << " left]" << endl;
    return NULL;
}

int main() {
    int listenfd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenfd < 0) { perror("socket"); exit(-1); }

    int opt = 1;
    setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(listenfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind"); exit(-1);
    }
    if (listen(listenfd, 10) < 0) { perror("listen"); exit(-1); }

    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].active = false;

    cout << "Group chat server listening on port " << PORT << " ..." << endl;

    while (1) {
        struct sockaddr_in cli_addr;
        socklen_t len = sizeof(cli_addr);
        int connfd = accept(listenfd, (struct sockaddr *)&cli_addr, &len);
        if (connfd < 0) { perror("accept"); continue; }

        int *tArg = new int(connfd);
        pthread_t tid;
        pthread_create(&tid, NULL, clientThread, tArg);
        pthread_detach(tid);
    }

    close(listenfd);
    return 0;
}
