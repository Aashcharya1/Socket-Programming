# Socket Programming-I Lab Assignment

## Author
- Name: [Your Name]
- Roll Number: [Your Roll Number]
- Course: Computer Networks (Socket Programming-I Lab)

## Overview
This submission contains three multi-client IPv4 TCP chat servers that broadcast messages to all connected clients except the sender:

- `server_poll.c`: Q1 implementation using `poll()` (I/O multiplexing, no threads/processes)
- `server_thread.c`: Q2 implementation using `pthread` (one thread per client)
- `server_select.c`: Q3 implementation using `select()` (I/O multiplexing, no threads/processes)
- `client.c`: common chat client for testing all servers

All servers:
- Use `socket()`, `setsockopt(SO_REUSEADDR)`, `bind()`, `listen()`, `accept()`
- Support concurrent client communication
- Broadcast received messages to all other active clients
- Handle client disconnects gracefully
- Remove dead sockets dynamically

## Input/Output Format
- Input from client: plain text lines entered in terminal (up to 1024 bytes per `recv` read)
- Server output to clients: messages prefixed with sender identity
  - Format: `[Client <socket_fd>]: <message>`
- Server terminal logs:
  - Client connection events (`connected from IP:PORT`)
  - Client disconnection events (`Client <fd> disconnected`)
  - Rejection logs when server is full / limits are reached

## File-to-Question Mapping
- Q1 -> `server_poll.c`
- Q2 -> `server_thread.c`
- Q3 -> `server_select.c`

## Compilation Instructions (Linux)
Use GCC on Linux/WSL (POSIX sockets + pthreads).

If you are on Windows, run these commands inside WSL (Ubuntu) because the code uses POSIX headers such as `arpa/inet.h` and `sys/socket.h`.

```bash
gcc -Wall -Wextra -pedantic server_poll.c -o server_poll
gcc -Wall -Wextra -pedantic server_thread.c -o server_thread -pthread
gcc -Wall -Wextra -pedantic server_select.c -o server_select
gcc -Wall -Wextra -pedantic client.c -o client
```

## Run Instructions
Choose one server and run it with a port number.

### Q1: poll() server
```bash
./server_poll 8080
```

### Q2: multithreaded server
```bash
./server_thread 8081
```

### Q3: select() server
```bash
./server_select 8082
```

### Client (for any server)
Open multiple terminals and run:

```bash
./client 127.0.0.1 8080
```

Replace port `8080` with whichever server port you started.

## Example Test Procedure
1. Start one server in Terminal 1 (example: `./server_poll 8080`).
2. Open Terminal 2 and Terminal 3.
3. Start client in both terminals:
   - `./client 127.0.0.1 8080`
4. Type `Hello from client A` in Terminal 2 client.
5. Verify Terminal 3 client receives:
   - `[Client <fd>]: Hello from client A`
6. Close one client (Ctrl+C) and verify server logs clean disconnection without crashing.

## Notes for Evaluation
- The sender does not receive its own broadcast.
- `SO_REUSEADDR` is enabled for quick restart after stopping server.
- `SIGPIPE` is ignored to prevent server/client crash when sending to closed sockets.
- All critical system calls include error checks and cleanup paths.
- The `select()` implementation handles `FD_SETSIZE` limit explicitly.

## Limitations
- Message boundaries follow TCP stream behavior; each `recv` chunk is broadcast as received.
- Maximum clients:
  - `server_poll.c`: 100 clients (configurable via `MAX_CLIENTS`)
  - `server_thread.c`: 100 clients (configurable via `MAX_CLIENTS`)
  - `server_select.c`: limited by `FD_SETSIZE`
