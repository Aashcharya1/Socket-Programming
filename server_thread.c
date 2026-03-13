#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CLIENTS 100
#define BUF_SIZE 1024
#define LISTEN_BACKLOG 16

typedef struct {
    int fd;
} client_arg_t;

static int clients[MAX_CLIENTS];
static pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;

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

static void init_clients(void) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i] = -1;
    }
}

static int add_client_locked(int fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] == -1) {
            clients[i] = fd;
            return 0;
        }
    }
    return -1;
}

static void remove_client_locked(int fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] == fd) {
            clients[i] = -1;
            return;
        }
    }
}

static void broadcast_message_locked(int sender_fd, const char *msg, size_t len) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        int peer_fd = clients[i];
        if (peer_fd == -1 || peer_fd == sender_fd) {
            continue;
        }

        if (send_all(peer_fd, msg, len) < 0) {
            perror("send");
            close(peer_fd);
            clients[i] = -1;
            printf("Client %d removed due to send failure\n", peer_fd);
        }
    }
}

static void *client_thread(void *arg) {
    client_arg_t *carg = (client_arg_t *)arg;
    int client_fd = carg->fd;
    free(carg);

    char buf[BUF_SIZE];
    while (1) {
        ssize_t n = recv(client_fd, buf, sizeof(buf) - 1, 0);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            break;
        }

        buf[n] = '\0';

        char out[BUF_SIZE + 64];
        int out_len = snprintf(out, sizeof(out), "[Client %d]: %s", client_fd, buf);
        if (out_len < 0) {
            continue;
        }
        if ((size_t)out_len >= sizeof(out)) {
            out_len = (int)(sizeof(out) - 1);
            out[out_len] = '\0';
        }

        pthread_mutex_lock(&clients_mutex);
        broadcast_message_locked(client_fd, out, (size_t)out_len);
        pthread_mutex_unlock(&clients_mutex);
    }

    pthread_mutex_lock(&clients_mutex);
    remove_client_locked(client_fd);
    pthread_mutex_unlock(&clients_mutex);

    close(client_fd);
    printf("Client %d disconnected\n", client_fd);
    return NULL;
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
    init_clients();

    int server_fd = setup_listener(port);
    if (server_fd < 0) {
        return 1;
    }

    printf("threaded server listening on port %d\n", port);

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept");
            continue;
        }

        pthread_mutex_lock(&clients_mutex);
        int add_ok = add_client_locked(client_fd);
        pthread_mutex_unlock(&clients_mutex);

        if (add_ok < 0) {
            const char *msg = "Server full. Try again later.\n";
            (void)send_all(client_fd, msg, strlen(msg));
            close(client_fd);
            printf("Rejected client: server full\n");
            continue;
        }

        printf("Client %d connected from %s:%d\n",
               client_fd,
               inet_ntoa(client_addr.sin_addr),
               ntohs(client_addr.sin_port));

        client_arg_t *arg_ptr = (client_arg_t *)malloc(sizeof(client_arg_t));
        if (arg_ptr == NULL) {
            perror("malloc");
            pthread_mutex_lock(&clients_mutex);
            remove_client_locked(client_fd);
            pthread_mutex_unlock(&clients_mutex);
            close(client_fd);
            continue;
        }
        arg_ptr->fd = client_fd;

        pthread_t tid;
        if (pthread_create(&tid, NULL, client_thread, arg_ptr) != 0) {
            perror("pthread_create");
            free(arg_ptr);
            pthread_mutex_lock(&clients_mutex);
            remove_client_locked(client_fd);
            pthread_mutex_unlock(&clients_mutex);
            close(client_fd);
            continue;
        }

        if (pthread_detach(tid) != 0) {
            perror("pthread_detach");
        }
    }

    close(server_fd);
    return 0;
}
