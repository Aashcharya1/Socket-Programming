#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CLIENTS 100
#define BUF_SIZE 1024
#define LISTEN_BACKLOG 16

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

static int setup_listener(int port) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return -1;
    }

    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt(SO_REUSEADDR)");
        close(server_fd);
        return -1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        return -1;
    }

    if (listen(server_fd, LISTEN_BACKLOG) < 0) {
        perror("listen");
        close(server_fd);
        return -1;
    }

    return server_fd;
}

static void remove_client(struct pollfd *fds, int idx) {
    if (fds[idx].fd != -1) {
        close(fds[idx].fd);
        fds[idx].fd = -1;
        fds[idx].events = 0;
        fds[idx].revents = 0;
    }
}

static void broadcast_message(struct pollfd *fds, int sender_fd, const char *msg, size_t len) {
    for (int i = 1; i <= MAX_CLIENTS; i++) {
        if (fds[i].fd == -1 || fds[i].fd == sender_fd) {
            continue;
        }
        if (send_all(fds[i].fd, msg, len) < 0) {
            perror("send");
            printf("Client %d removed due to send failure\n", fds[i].fd);
            remove_client(fds, i);
        }
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port: %s\n", argv[1]);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    int server_fd = setup_listener(port);
    if (server_fd < 0) {
        return 1;
    }

    struct pollfd fds[MAX_CLIENTS + 1];
    for (int i = 0; i <= MAX_CLIENTS; i++) {
        fds[i].fd = -1;
        fds[i].events = 0;
        fds[i].revents = 0;
    }

    fds[0].fd = server_fd;
    fds[0].events = POLLIN;

    printf("poll server listening on port %d\n", port);

    while (1) {
        int ready = poll(fds, MAX_CLIENTS + 1, -1);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("poll");
            break;
        }

        if (fds[0].revents & POLLIN) {
            struct sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
            if (client_fd < 0) {
                perror("accept");
            } else {
                int added = 0;
                for (int i = 1; i <= MAX_CLIENTS; i++) {
                    if (fds[i].fd == -1) {
                        fds[i].fd = client_fd;
                        fds[i].events = POLLIN;
                        added = 1;
                        printf("Client %d connected from %s:%d\n",
                               client_fd,
                               inet_ntoa(client_addr.sin_addr),
                               ntohs(client_addr.sin_port));
                        break;
                    }
                }

                if (!added) {
                    const char *msg = "Server full. Try again later.\n";
                    (void)send_all(client_fd, msg, strlen(msg));
                    close(client_fd);
                    printf("Rejected client: server full\n");
                }
            }
        }

        for (int i = 1; i <= MAX_CLIENTS; i++) {
            if (fds[i].fd == -1) {
                continue;
            }

            if (!(fds[i].revents & (POLLIN | POLLERR | POLLHUP | POLLNVAL))) {
                continue;
            }

            char buf[BUF_SIZE];
            ssize_t n = recv(fds[i].fd, buf, sizeof(buf) - 1, 0);
            if (n < 0 && errno == EINTR) {
                continue;
            }

            if (n <= 0) {
                printf("Client %d disconnected\n", fds[i].fd);
                remove_client(fds, i);
                continue;
            }

            buf[n] = '\0';

            char out[BUF_SIZE + 64];
            int out_len = snprintf(out, sizeof(out), "[Client %d]: %s", fds[i].fd, buf);
            if (out_len < 0) {
                continue;
            }
            if ((size_t)out_len >= sizeof(out)) {
                out_len = (int)(sizeof(out) - 1);
                out[out_len] = '\0';
            }

            broadcast_message(fds, fds[i].fd, out, (size_t)out_len);
        }
    }

    for (int i = 0; i <= MAX_CLIENTS; i++) {
        if (fds[i].fd != -1) {
            close(fds[i].fd);
        }
    }

    return 0;
}
