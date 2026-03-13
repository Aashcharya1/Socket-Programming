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

static int recompute_fdmax(fd_set *master_set, int current_max) {
    for (int i = current_max; i >= 0; i--) {
        if (FD_ISSET(i, master_set)) {
            return i;
        }
    }
    return 0;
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

    int listener_fd = setup_listener(port);
    if (listener_fd < 0) {
        return 1;
    }

    fd_set master_set;
    fd_set read_set;
    FD_ZERO(&master_set);
    FD_ZERO(&read_set);

    FD_SET(listener_fd, &master_set);
    int fdmax = listener_fd;

    printf("select server listening on port %d\n", port);

    while (1) {
        read_set = master_set;
        int ready = select(fdmax + 1, &read_set, NULL, NULL, NULL);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("select");
            break;
        }

        for (int i = 0; i <= fdmax; i++) {
            if (!FD_ISSET(i, &read_set)) {
                continue;
            }

            if (i == listener_fd) {
                struct sockaddr_in client_addr;
                socklen_t client_len = sizeof(client_addr);
                int client_fd = accept(listener_fd, (struct sockaddr *)&client_addr, &client_len);
                if (client_fd < 0) {
                    perror("accept");
                    continue;
                }

                if (client_fd >= FD_SETSIZE) {
                    const char *msg = "Too many clients for select(). Try later.\n";
                    (void)send_all(client_fd, msg, strlen(msg));
                    close(client_fd);
                    printf("Rejected client: FD_SETSIZE limit reached\n");
                    continue;
                }

                FD_SET(client_fd, &master_set);
                if (client_fd > fdmax) {
                    fdmax = client_fd;
                }

                printf("Client %d connected from %s:%d\n",
                       client_fd,
                       inet_ntoa(client_addr.sin_addr),
                       ntohs(client_addr.sin_port));
                continue;
            }

            char buf[BUF_SIZE];
            ssize_t n = recv(i, buf, sizeof(buf) - 1, 0);
            if (n < 0 && errno == EINTR) {
                continue;
            }
            if (n <= 0) {
                printf("Client %d disconnected\n", i);
                close(i);
                FD_CLR(i, &master_set);
                if (i == fdmax) {
                    fdmax = recompute_fdmax(&master_set, fdmax);
                }
                continue;
            }

            buf[n] = '\0';

            char out[BUF_SIZE + 64];
            int out_len = snprintf(out, sizeof(out), "[Client %d]: %s", i, buf);
            if (out_len < 0) {
                continue;
            }
            if ((size_t)out_len >= sizeof(out)) {
                out_len = (int)(sizeof(out) - 1);
                out[out_len] = '\0';
            }

            for (int j = 0; j <= fdmax; j++) {
                if (!FD_ISSET(j, &master_set) || j == listener_fd || j == i) {
                    continue;
                }

                if (send_all(j, out, (size_t)out_len) < 0) {
                    perror("send");
                    close(j);
                    FD_CLR(j, &master_set);
                    if (j == fdmax) {
                        fdmax = recompute_fdmax(&master_set, fdmax);
                    }
                    printf("Client %d removed due to send failure\n", j);
                }
            }
        }
    }

    for (int i = 0; i <= fdmax; i++) {
        if (FD_ISSET(i, &master_set)) {
            close(i);
        }
    }

    return 0;
}
