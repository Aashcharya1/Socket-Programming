#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define BUF_SIZE 1024

static volatile sig_atomic_t keep_running = 1;

static void handle_sigint(int signo) {
    (void)signo;
    keep_running = 0;
}

static int send_all(int fd, const char *buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, buf + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <server_ip> <port>\n", argv[0]);
        return 1;
    }

    const char *server_ip = argv[1];
    int port = atoi(argv[2]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port: %s\n", argv[2]);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, handle_sigint);

    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return 1;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons((uint16_t)port);

    if (inet_pton(AF_INET, server_ip, &server_addr.sin_addr) != 1) {
        fprintf(stderr, "Invalid IPv4 address: %s\n", server_ip);
        close(sock_fd);
        return 1;
    }

    if (connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        close(sock_fd);
        return 1;
    }

    printf("Connected to %s:%d\n", server_ip, port);
    printf("Type messages and press Enter. Press Ctrl+C to quit.\n");

    int stdin_open = 1;

    while (keep_running) {
        fd_set read_set;
        FD_ZERO(&read_set);

        if (stdin_open) {
            FD_SET(STDIN_FILENO, &read_set);
        }
        FD_SET(sock_fd, &read_set);

        int maxfd = (STDIN_FILENO > sock_fd) ? STDIN_FILENO : sock_fd;
        int ready = select(maxfd + 1, &read_set, NULL, NULL, NULL);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("select");
            break;
        }

        if (stdin_open && FD_ISSET(STDIN_FILENO, &read_set)) {
            char out[BUF_SIZE];
            if (fgets(out, sizeof(out), stdin) == NULL) {
                stdin_open = 0;
                if (shutdown(sock_fd, SHUT_WR) < 0) {
                    perror("shutdown");
                }
            } else {
                size_t len = strlen(out);
                if (len > 0 && send_all(sock_fd, out, len) < 0) {
                    perror("send");
                    break;
                }
            }
        }

        if (FD_ISSET(sock_fd, &read_set)) {
            char in[BUF_SIZE + 1];
            ssize_t n = recv(sock_fd, in, BUF_SIZE, 0);
            if (n <= 0) {
                printf("Server disconnected\n");
                break;
            }

            in[n] = '\0';
            fputs(in, stdout);
            fflush(stdout);
        }
    }

    close(sock_fd);
    printf("Client exited\n");
    return 0;
}
