#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

extern int nili_net_resolve(const char *, uint16_t, int, int, int, struct addrinfo **);
extern void nili_net_free_addresses(struct addrinfo *);
extern int nili_net_numeric_host(const struct sockaddr *, socklen_t, char *, socklen_t);
extern int nili_net_socket(int, int, int);
extern int nili_net_bind(int, const struct sockaddr *, socklen_t);
extern int nili_net_listen(int, int);
extern int nili_net_local(int, struct sockaddr *, socklen_t *);
extern int nili_net_peer(int, struct sockaddr *, socklen_t *);
extern int nili_net_reuse_addr(int);
extern int nili_net_connect(int, const struct sockaddr *, socklen_t, int);
extern int nili_net_accept(int, struct sockaddr *, socklen_t *, int);
extern ssize_t nili_net_send(int, const void *, size_t, const struct sockaddr *, socklen_t, int);
extern ssize_t nili_net_recv(int, void *, size_t, struct sockaddr *, socklen_t *, int);
extern int nili_net_shutdown(int, int);
extern int nili_net_close(int);

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "linux_net:%d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)

static volatile sig_atomic_t interrupted;
static void interrupt_wait(int signal_number) {
    (void)signal_number;
    interrupted = 1;
}

static int64_t now_ms(void) {
    struct timespec time;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &time) == 0);
    return 1000 * (int64_t)time.tv_sec + time.tv_nsec / 1000000;
}

static void socket_flags(int fd) {
    int descriptor = fcntl(fd, F_GETFD);
    int status = fcntl(fd, F_GETFL);
    CHECK(descriptor >= 0 && (descriptor & FD_CLOEXEC));
    CHECK(status >= 0 && (status & O_NONBLOCK));
}

static void closes(int fd) {
    CHECK(nili_net_close(fd) == 0);
    CHECK(fcntl(fd, F_GETFD) == -1 && errno == EBADF);
}

static int open_socket(const struct addrinfo *info) {
    int fd = nili_net_socket(info->ai_family, info->ai_socktype, info->ai_protocol);
    CHECK(fd >= 0);
    socket_flags(fd);
    return fd;
}

static socklen_t local_socket(int fd, struct sockaddr_storage *endpoint, int family) {
    socklen_t size = sizeof(*endpoint);
    CHECK(nili_net_local(fd, (struct sockaddr *)endpoint, &size) == 0);
    CHECK(endpoint->ss_family == family);
    return size;
}

static void tcp(const struct addrinfo *info) {
    struct sockaddr_storage endpoint = {0}, peer = {0};
    int listener = open_socket(info);
    int reuse = 0;
    socklen_t option_size = sizeof(reuse);
    CHECK(nili_net_reuse_addr(listener) == 0);
    CHECK(getsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, &option_size) == 0 && reuse == 1);
    CHECK(nili_net_bind(listener, info->ai_addr, info->ai_addrlen) == 0);
    socklen_t size = local_socket(listener, &endpoint, info->ai_family);
    struct sockaddr *address = (struct sockaddr *)&endpoint;

    // A bound port without a listener cannot be stolen, and a connect must report SO_ERROR.
    int refused = open_socket(info);
    CHECK(nili_net_connect(refused, address, size, 250) == -ECONNREFUSED);
    closes(refused);
    CHECK(nili_net_listen(listener, 4) == 0);
    CHECK(nili_net_accept(listener, NULL, NULL, 0) == -ETIMEDOUT);

    struct sigaction action = { .sa_handler = interrupt_wait };
    struct sigaction previous;
    struct itimerval tick = { .it_interval.tv_usec = 2000, .it_value.tv_usec = 2000 };
    struct itimerval stopped = {0};
    sigemptyset(&action.sa_mask);
    interrupted = 0;
    CHECK(sigaction(SIGALRM, &action, &previous) == 0);
    CHECK(setitimer(ITIMER_REAL, &tick, NULL) == 0);
    int64_t before = now_ms();
    CHECK(nili_net_accept(listener, NULL, NULL, 30) == -ETIMEDOUT);
    CHECK(now_ms() - before >= 20 && interrupted);
    CHECK(setitimer(ITIMER_REAL, &stopped, NULL) == 0);
    CHECK(sigaction(SIGALRM, &previous, NULL) == 0);

    int client = open_socket(info);
    socklen_t remote_size = sizeof(peer);
    CHECK(nili_net_peer(client, (struct sockaddr *)&peer, &remote_size) == -ENOTCONN);
    int small = 4096;
    CHECK(setsockopt(client, SOL_SOCKET, SO_SNDBUF, &small, sizeof(small)) == 0);
    CHECK(nili_net_connect(client, address, size, 500) == 0);
    remote_size = sizeof(peer);
    CHECK(nili_net_peer(client, (struct sockaddr *)&peer, &remote_size) == 0);
    CHECK(remote_size == size && !memcmp(address, &peer, size));
    socklen_t peer_size = sizeof(peer);
    int server = nili_net_accept(listener, (struct sockaddr *)&peer, &peer_size, 500);
    CHECK(server >= 0 && peer.ss_family == info->ai_family && peer_size == size);
    socket_flags(server);
    CHECK(nili_net_recv(server, &small, 1, NULL, NULL, 20) == -ETIMEDOUT);

    // A small kernel send buffer and an unread peer force a partial write.
    unsigned char data[256 * 1024], buffer[1024];
    for (size_t i = 0; i < sizeof(data); ++i) data[i] = (unsigned char)i;
    ssize_t sent = nili_net_send(client, data, sizeof(data), NULL, 0, 500);
    CHECK(sent > 0 && (size_t)sent < sizeof(data));
    for (ssize_t at = 0; at < sent;) {
        size_t remaining = (size_t)(sent - at);
        size_t limit = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        ssize_t got = nili_net_recv(server, buffer, limit, NULL, NULL, 500);
        CHECK(got > 0 && (size_t)got <= limit && !memcmp(data + at, buffer, (size_t)got));
        at += got;
    }
    CHECK(nili_net_shutdown(client, SHUT_WR) == 0);
    CHECK(nili_net_recv(server, buffer, sizeof(buffer), NULL, NULL, 500) == 0);
    CHECK(signal(SIGPIPE, SIG_DFL) != SIG_ERR);
    CHECK(nili_net_send(client, data, 1, NULL, 0, 500) == -EPIPE);
    closes(server);
    closes(client);
    closes(listener);
}

static void udp(const struct addrinfo *info) {
    struct sockaddr_storage endpoint, peer;
    int receiver = open_socket(info), sender = open_socket(info);
    CHECK(nili_net_bind(receiver, info->ai_addr, info->ai_addrlen) == 0);
    socklen_t size = local_socket(receiver, &endpoint, info->ai_family);
    const unsigned char packet[] = { 0, 0xab, 0xff, 0 };
    unsigned char buffer[sizeof(packet)];
    CHECK(nili_net_send(sender, packet, sizeof(packet), (struct sockaddr *)&endpoint, size, 500) == sizeof(packet));
    socklen_t peer_size = sizeof(peer);
    CHECK(nili_net_recv(receiver, buffer, sizeof(buffer), (struct sockaddr *)&peer, &peer_size, 500) == sizeof(packet));
    CHECK(peer.ss_family == info->ai_family && peer_size == size);
    CHECK(!memcmp(packet, buffer, sizeof(packet)));
    CHECK(nili_net_send(receiver, packet, 0, (struct sockaddr *)&peer, peer_size, 500) == 0);
    CHECK(nili_net_recv(sender, buffer, sizeof(buffer), NULL, NULL, 500) == 0);
    CHECK(nili_net_recv(sender, buffer, sizeof(buffer), NULL, NULL, 20) == -ETIMEDOUT);
    closes(sender);
    closes(receiver);
}

int test_linux_net(void) {
    struct addrinfo *results = NULL;
    CHECK(nili_net_resolve("localhost", 65535, AF_UNSPEC, SOCK_STREAM, 0, &results) == 0);
    CHECK(results != NULL);
    for (const struct addrinfo *r = results; r; r = r->ai_next) {
        char numeric[NI_MAXHOST];
        CHECK(r->ai_family == AF_INET || r->ai_family == AF_INET6);
        CHECK(nili_net_numeric_host(r->ai_addr, r->ai_addrlen, numeric, sizeof(numeric)) == 0);
        CHECK(numeric[0] != '\0');
        unsigned port = r->ai_family == AF_INET ? ntohs(((struct sockaddr_in *)r->ai_addr)->sin_port)
                                                : ntohs(((struct sockaddr_in6 *)r->ai_addr)->sin6_port);
        CHECK(port == 65535);
    }
    nili_net_free_addresses(results);
    CHECK(nili_net_resolve("localhost", 0, 0x7fff, SOCK_STREAM, 0, &results) == EAI_FAMILY);
    CHECK(nili_net_close(-1) == -EBADF);
    for (size_t i = 0; i < 2; ++i) {
        int family = i == 0 ? AF_INET : AF_INET6;
        const char *host = i == 0 ? "127.0.0.1" : "::1";
        CHECK(nili_net_resolve(host, 0, family, SOCK_STREAM, 1, &results) == 0);
        CHECK(results && results->ai_family == family);
        tcp(results);
        nili_net_free_addresses(results);
        CHECK(nili_net_resolve(host, 0, family, SOCK_DGRAM, 1, &results) == 0);
        CHECK(results && results->ai_family == family);
        udp(results);
        nili_net_free_addresses(results);
    }
    puts("Linux native TCP, UDP and resolver tests passed");
    return 0;
}
