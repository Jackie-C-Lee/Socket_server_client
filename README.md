# FTP File Transfer System

![C++](https://img.shields.io/badge/C++-17-blue.svg?style=flat&logo=c%2B%2B)
![Platform](https://img.shields.io/badge/Platform-Windows-lightgrey.svg?style=flat&logo=windows)
![License](https://img.shields.io/badge/License-MIT-green.svg?style=flat)
![Status](https://img.shields.io/badge/Status-Stable-brightgreen.svg?style=flat)

A lightweight **File Transfer Protocol (FTP) system** built from scratch using **Windows Socket Programming** in modern C++17. Features a custom binary application-layer protocol, packet fragmentation for large file transfer, and an interactive client-side menu with real-time chat capabilities.

---

## Table of Contents

- [Features](#features)
- [Architecture](#architecture)
- [Custom Protocol Design](#custom-protocol-design)
- [Technical Highlights](#technical-highlights)
- [Project Structure](#project-structure)
- [Prerequisites](#prerequisites)
- [Build & Run](#build--run)
- [Usage Guide](#usage-guide)
- [Demo Workflow](#demo-workflow)
- [Troubleshooting](#troubleshooting)
- [Future Roadmap](#future-roadmap)
- [License](#license)

---

## Features

| # | Feature | Description |
|---|---------|-------------|
| 📥 | **File Download** | Request any file from the server and receive it chunk-by-chunk with automatic reassembly |
| 📤 | **File Upload** | Upload local files to the server with progress tracking via packet fragmentation |
| 🗑️ | **File Deletion** | Remotely delete files on the server through a single command |
| 📁 | **Directory Creation** | Create nested directories on the server using `std::filesystem::create_directories` |
| 🔀 | **Path Switching** | Dynamically change the server's working directory during an active session |
| 📋 | **Local File Listing** | Browse local filesystem entries (files & directories) before deciding what to upload |
| 💬 | **Interactive Chat** | Bidirectional real-time messaging between client and server for debugging or communication |
| 🔌 | **Session Management** | Graceful connect/disconnect with proper resource cleanup via RAII |
| ⚡ | **Efficient I/O** | Single-buffer packet fragmentation with fixed 10KB message headers for predictable memory usage |

---

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                     APPLICATION LAYER                        │
│  ┌──────────────────┐          ┌──────────────────┐         │
│  │   FTPClient      │          │    FTPServer     │         │
│  │                  │  TCP/IP  │                  │         │
│  │  • Download      │◄────────►│  • File I/O      │         │
│  │  • Upload        │  Port:   │  • Directory Ops │         │
│  │  • Chat          │   8888   │  • Chat Handler  │         │
│  │  • Delete/Create │          │  • Path Manager  │         │
│  └────────┬─────────┘          └────────┬─────────┘         │
│           │                             │                   │
│  ┌────────▼─────────────────────────────▼─────────┐         │
│  │           Custom Binary Protocol                │         │
│  │  MessageHeader (union-based, 1-byte aligned)    │         │
│  │  14 Message Types | 10KB Fixed-Size Packets      │         │
│  └────────────────────────┬───────────────────────┘         │
│                           │                                  │
│  ┌────────────────────────▼───────────────────────┐         │
│  │           TRANSPORT LAYER                       │         │
│  │     Windows Sockets API (WinSock2)              │         │
│  │     TCP | IPv4 | INADDR_ANY Binding             │         │
│  └────────────────────────────────────────────────┘         │
└─────────────────────────────────────────────────────────────┘
```

The system follows a **client-server model** over TCP. The client initiates requests asynchronously via an interactive menu, while the server listens continuously for incoming connections and processes each request based on a custom message type enumeration.

---

## Custom Protocol Design

### Message Types

The application defines a **14-message-type** protocol to handle all operations:

| Message Type | Enum Value | Direction | Purpose |
|-------------|------------|-----------|---------|
| `FILENAME` | 1 | Client → Server | Request file download by name |
| `FILESIZE` | 2 | Server → Client | Inform client of requested file size |
| `READY_READ` | 3 | Client → Server | Confirm readiness to receive data |
| `SENDFILE` | 4 | Server → Client | Transmit file data packet |
| `SUCCESS` | 5 | Bidirectional | Acknowledge successful operation |
| `OPENFILE_FAILED` | 6 | Server → Client | File not found on server |
| `END_SESSION` | 7 | Client → Server | Gracefully terminate connection |
| `CHAT_END` | 10 | Bidirectional | End chat mode |
| `CHAT_MESSAGE` | 11 | Bidirectional | Chat message payload |
| `CREATE_DIRECTORY` | 12 | Client → Server | Request directory creation |
| `OPERATION_SUCCESS` | 13 | Server → Client | Generic success response |
| `OPERATION_FAILED` | 14 | Server → Client | Generic failure response |
| `DELETE_FILE` | 15 | Client → Server | Request file deletion |
| `UPLOAD_FILENAME` | 18 | Client → Server | Initiate file upload |
| `UPLOAD_FILE` | 19 | Server → Client | Acknowledge upload readiness |
| `UPLOAD_READY` | 20 | Client → Server | Transmit upload data packet |
| `CHANGE_PATH` | 17 | Client → Server | Change server working directory |

### Packet Structure

```cpp
#pragma pack(1)                     // 1-byte alignment for compact transmission
struct MessageHeader {
    MessageType msgID;              // 4 bytes: message type identifier

    union {
        struct {                    // File transfer info
            char fileName[256];     // Requested/sent filename
            int  fileSize;          // Total file size in bytes
            char filePath[1024];    // Full path for path switching
            int  pathSize;          // Length of the path string
        } fileInfo;

        struct {                    // Directory creation info
            char dirPath[1024];     // Target directory path
        } dirInfo;

        struct {                    // File data packet
            int  startPos;          // Byte offset in the file
            int  size;              // Payload size in this packet
            char buffer[10228];     // Actual file data (BUFFER_SIZE - 3*sizeof(int))
        } packet;

        struct {                    // Chat message payload
            char message[10228];    // Text message content
        } chat;
    };
};
#pragma pack()
```

**Key design decisions:**
- Fixed-size 10KB header for predictable network I/O
- `union` eliminates unnecessary memory allocation per message
- `#pragma pack(1)` removes padding for compact wire format
- Packet payload = `10240 - 3*4 = 10228` bytes — calculated at compile time

---

## Technical Highlights

| Technique | Implementation | Benefit |
|-----------|---------------|---------|
| **RAII** | `SocketManager` wraps `WSAStartup`/`WSACleanup`; `FTPClient`/`FTPServer` destructor calls `closesocket` | Guaranteed resource cleanup even on exceptions |
| **Smart Pointers** | `std::unique_ptr<char[]>` for file buffers | Automatic memory deallocation, no manual `delete[]` |
| **Packet Fragmentation** | Large files split into 10KB chunks; each chunk carries `startPos` + `size` for reassembly | Handles files of arbitrary size without memory blowup |
| **Zero-Copy Union** | Single `MessageHeader` serves 4 different message layouts via `union` | No dynamic allocation per message type |
| **C++17 `std::filesystem`** | Directory iteration, file size query, path manipulation, existence checks | Cross-version consistency on Windows |
| **Interactive Console** | `_getch()` for single-key navigation, `system("cls")` for screen refresh | Smooth user experience without external UI library |

---

## Project Structure

```
Socket_server_client/
├── dajiade.hpp          # Shared header: protocol constants, MessageHeader, Utils, SocketManager
├── myServer.cpp         # Server implementation: FTPServer class + main()
├── myClient.cpp         # Client implementation: FTPClient class + main()
├── process_guide.pdf    # Comprehensive build & setup guide (Chinese)
└── README.md            # This file
```

**Compiled outputs** (after build):
```
FTPServer.exe            # Server executable — run first
FTPClient.exe            # Client executable — run second
```

---

## Prerequisites

- **Windows** operating system
- **MinGW-w64** (GCC 8.1.0+) or **MSYS2** with `mingw-w64-x86_64-gcc`
  - *Note: GCC 8.1.0 has known `std::filesystem` bugs on Windows. **GCC 9.0+ recommended.** *
- **Windows Sockets** (`ws2_32.lib`) — included with MinGW-w64

Verify your installation:
```bash
g++ --version          # Should show >= 9.x for best results
```

---

## Build & Run

### Quick Build (Manual)

```bash
# Compile server
g++ -std=c++17 myServer.cpp -o FTPServer.exe -lws2_32

# Compile client
g++ -std=c++17 myClient.cpp -o FTPClient.exe -lws2_32
```

### Using build.bat (if available)

```bash
build.bat
```

### Execution

**Step 1 — Start the server** (in Terminal 1):
```bash
./FTPServer.exe
```

**Step 2 — Start the client** (in Terminal 2):
```bash
./FTPClient.exe
```

> ⚠️ **Important:** The server must be running *before* the client attempts to connect. Both connect via `localhost:8888`.

---

## Usage Guide

After launching the client, you'll see an interactive menu:

```
=== FTP Client ===
a: Chat with server
b: Download file
c: Exit
d: Delete file
e: Change directory path
f: List files (local only)
g: Create directory
h: Upload file
Enter your choice:
```

### Operations

| Key | Action | What Happens |
|-----|--------|--------------|
| **a** | Chat | Type messages back-and-forth with the server. Type `exit` to leave chat. |
| **b** | Download | Enter a filename → server locates the file → transmits in chunks → saved locally |
| **c** | Exit | Sends `END_SESSION` to server and gracefully closes the connection |
| **d** | Delete | Enter a filename to remove it from the server's current directory |
| **e** | Change Path | Switch the server's working directory (e.g., `C:\uploads\`) |
| **f** | List Files | Browse local files and directories before selecting an upload target |
| **g** | Create Directory | Create a new directory (including nested paths) on the server |
| **h** | Upload | Enter a local filename → file read into buffer → transmitted in packets → saved on server |

---

## Demo Workflow

### Upload a File
```
1. Client selects 'h'
2. Enter filename: test.txt
3. Client reads test.txt → sends UPLOAD_FILENAME with metadata
4. Server allocates buffer → replies UPLOAD_FILE
5. Client sends data in 10KB packets with UPLOAD_READY
6. Server reassembles and writes to disk → sends SUCCESS
```

### Download a File
```
1. Client selects 'b'
2. Enter filename: document.pdf
3. Server finds file → sends FILESIZE
4. Client allocates buffer → sends READY_READ
5. Server streams file in 10KB chunks
6. Client reassembles chunks by startPos → writes to disk → sends SUCCESS
```

---

## Troubleshooting

| Symptom | Likely Cause | Solution |
|---------|-------------|----------|
| `'g++' is not recognized` | MinGW not in PATH | Add `C:\msys64\mingw64\bin` to system PATH |
| `WinSock2.h: No such file` | Using Linux GCC | Use Windows-native MinGW-w64, not WSL |
| `undefined reference to WSAStartup` | Missing link flag | Add `-lws2_32` to compile command |
| Connection refused | Server not running | Start `FTPServer.exe` first |
| Port already in use | Previous instance still running | Kill existing `FTPServer.exe` processes |
| `std::filesystem` compile errors | GCC too old | Upgrade to GCC 9.0+ (MSYS2: `pacman -S mingw-w64-x86_64-gcc`) |

---

## Future Roadmap

- [ ] **Multi-client support** — Thread pool to handle concurrent connections
- [ ] **User authentication** — Login system with credential validation
- [ ] **Transfer progress bar** — Visual progress indicator for large files
- [ ] **Resume interrupted transfers** — Handle broken connections gracefully
- [ ] **GUI frontend** — Qt or ImGui-based desktop interface
- [ ] **Configuration file** — Port, buffer size, and path settings via JSON/INI
- [ ] **Logging system** — Timestamped operation logs for debugging and auditing
- [ ] **TLS encryption** — Secure file transfer over encrypted channels

---

## License

This project is licensed under the **MIT License** — feel free to use, modify, and distribute.

---

*Built with C++17, WinSock2, and a passion for systems programming. Feedback and contributions are welcome!*