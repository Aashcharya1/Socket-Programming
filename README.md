# Socket Programming-I Lab Assignment
**Multi-Client TCP Chat Servers**

## 👤 Author Information
- **Name:** Aashcharya Gorakh
- **Roll Number:** B23ES1001
- **Course:** Computer Networks (Socket Programming-2 Lab)

## 📝 Overview
This project contains three distinct implementations of a multi-client IPv4 TCP chat server, alongside a universal client. Each server broadcasts messages received from any client to all other currently connected clients in real-time.

The three architectures explore different concurrency models:
1. **`server_poll.c` (Question 1):** I/O Multiplexing using the `poll()` system call.
2. **`server_thread.c` (Question 2):** Multithreading using POSIX threads (`pthreads`).
3. **`server_select.c` (Question 3):** Legacy I/O Multiplexing using the `select()` system call.

## 📁 Current File Structure

```text
Socket-Programming/
├── .git/
├── B23ES1001_CN_Lab2.pdf
├── README.md
├── client.c
├── server_poll.c
├── server_thread.c
├── server_select.c
├── client
├── server_poll
├── server_thread
├── server_select
└── public/
	├── Q1.png
	├── Q2.png
	└── Q3.png
```

## 🗂️ File Mapping
| File | Assignment Question | Concurrency Model |
| :--- | :--- | :--- |
| `server_poll.c` | **Q1** | Single-threaded, non-blocking I/O multiplexing (`poll`) |
| `server_thread.c` | **Q2** | Multi-threaded (one detached thread per client, mutex-locked) |
| `server_select.c` | **Q3** | Single-threaded, non-blocking I/O multiplexing (`select`) |
| `client.c` | **All** | Universal chat client (uses `poll` for stdin/socket reading) |

## 🚀 Key Features & Edge Cases Handled
To ensure enterprise-grade stability, all servers implement the following safeguards:
* **Thread Safety (Q2):** Utilizes `pthread_mutex_t` to lock the global client array during connection, disconnection, and broadcasting to prevent race conditions.
* **Spurious Wakeup Protection (Q1 & Q3):** Listening sockets are set to `O_NONBLOCK` using `fcntl()` to prevent the server from hanging if a client disconnects before `accept()` is called.
* **`SIGPIPE` Immunity:** Uses `signal(SIGPIPE, SIG_IGN)` to prevent the server from crashing if it attempts to `send()` data to a client that has abruptly closed its socket.
* **Partial Send Handling:** Custom `send_all()` loops guarantee that large messages are fully transmitted even if the OS buffer is temporarily full.
* **Graceful Disconnects:** Dynamically removes clients from tracking arrays/sets upon detecting `recv()` returning `0`, freeing up slots for new connections.
* **`FD_SETSIZE` Guards (Q3):** Explicitly checks and rejects file descriptors exceeding the `select()` limit (typically 1024).

## 🛠️ Compilation Instructions (Linux/WSL)
You can compile the files using the GNU C Compiler (GCC). Since the multithreaded server uses POSIX threads, the `-pthread` flag is strictly required.

```bash
gcc -Wall -Wextra server_poll.c -o server_poll
gcc -Wall -Wextra server_thread.c -o server_thread -pthread
gcc -Wall -Wextra server_select.c -o server_select
gcc -Wall -Wextra client.c -o client
```

## 🏃‍♂️ Execution & Testing Guide
### 1. Start a Server

Open a terminal and start one of the servers on a port of your choice (e.g., 8080).

To run the `poll()` server (Q1):

```bash
./server_poll 8080
```

To run the multithreaded server (Q2):

```bash
./server_thread 8081
```

To run the `select()` server (Q3):

```bash
./server_select 8082
```

### 2. Connect Clients

Open multiple new terminal windows/panes to act as clients. Run the following command in each, matching the port of the server you started:

```bash
./client 127.0.0.1 8080
```

### 3. Test the Broadcast

1. Type a message in Client 1 and press Enter.
2. Verify the message appears in Client 2 and Client 3 as `[Client <FD>]: <message>`.
3. Note that Client 1 (the sender) does not receive its own message back.
4. Press `Ctrl+C` on Client 2.
5. Observe the server logs confirming `Client <FD> disconnected` without crashing the server or affecting Client 1 and Client 3.

## 📸 Execution Screenshots

### Question 1 (`server_poll.c`)
![Q1 Execution Screenshot](public/Q1.png)

### Question 2 (`server_thread.c`)
![Q2 Execution Screenshot](public/Q2.png)

### Question 3 (`server_select.c`)
![Q3 Execution Screenshot](public/Q3.png)


## ✅ Conclusion

This lab demonstrates three effective approaches for building a multi-client TCP chat server in C: `poll()`, `pthread`-based multithreading, and `select()`. All implementations successfully support concurrent client communication, reliable message broadcasting, and robust client disconnection handling. Together, these solutions provide a clear comparison of concurrency models and their practical trade-offs in socket programming.
