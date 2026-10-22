#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <string>
#include <cstring>
#include <cstdint>
#include <sys/socket.h>
#include <arpa/inet.h>

#define PORT 8080
#define HDR_LEN 7

enum MsgType : uint8_t {
    JOIN = 1,
    JOIN_OK,
    JOIN_ERR,
    HISTORY,
    HISTORY_END,
    CHAT,
    LIST_REQ,
    PEER_LIST,
    PEER_JOINED,
    PEER_LEFT,
    LEAVE
};

inline bool sendAll(int fd, const char *buf, int n) {
    while (n > 0) {
        int k = send(fd, buf, n, MSG_NOSIGNAL);
        if (k <= 0) return false;
        buf += k; n -= k;
    }
    return true;
}

inline bool recvAll(int fd, char *buf, int n) {
    while (n > 0) {
        int k = recv(fd, buf, n, 0);
        if (k <= 0) return false;
        buf += k; n -= k;
    }
    return true;
}

inline bool sendFrame(int fd, uint8_t type, uint32_t seq, const std::string &payload) {
    char hdr[HDR_LEN];
    uint32_t nseq = htonl(seq);
    uint16_t nlen = htons(payload.size());
    hdr[0] = type;
    memcpy(hdr + 1, &nseq, 4);
    memcpy(hdr + 5, &nlen, 2);
    return sendAll(fd, hdr, HDR_LEN) && sendAll(fd, payload.data(), payload.size());
}

inline bool recvFrame(int fd, uint8_t &type, uint32_t &seq, std::string &payload) {
    char hdr[HDR_LEN];
    if (!recvAll(fd, hdr, HDR_LEN)) return false;
    uint32_t nseq; uint16_t nlen;
    type = hdr[0];
    memcpy(&nseq, hdr + 1, 4);
    memcpy(&nlen, hdr + 5, 2);
    seq = ntohl(nseq);
    payload.assign(ntohs(nlen), '\0');
    return nlen == 0 || recvAll(fd, &payload[0], payload.size());
}

#endif
