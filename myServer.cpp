#include "dajiade.hpp"
#include<windows.h>

namespace FTP {
    class FTPServer {
    private:
        SOCKET serverSocket;
        SOCKET clientSocket;
        std::string currentPath;
        std::unique_ptr<char[]> fileBuffer;
        size_t fileSize;
        std::string clientFileName;
        bool isRunning;

    public:
        FTPServer() : serverSocket(INVALID_SOCKET), clientSocket(INVALID_SOCKET), 
                     fileSize(0), isRunning(false) {
            // currentPath = std::filesystem::current_path().string() + "\\";
            currentPath = ""; // Adjust this to your desired Server path
        }

        ~FTPServer() {
            cleanup();
        }

        bool start() {
            if (!SocketManager::initialize()) {
                Utils::printError("WSAStartup failed");
                return false;
            }

            serverSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (serverSocket == INVALID_SOCKET) {
                Utils::printError("Socket creation failed");
                return false;
            }

            sockaddr_in serverAddr;
            serverAddr.sin_family = AF_INET;
            serverAddr.sin_port = htons(SERVER_PORT);
            serverAddr.sin_addr.S_un.S_addr = ADDR_ANY;

            if (bind(serverSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) != 0) {
                Utils::printError("Bind failed");
                return false;
            }

            if (listen(serverSocket, 10) != 0) {
                Utils::printError("Listen failed");
                return false;
            }

            std::cout << "FTP Server started on port " << SERVER_PORT << std::endl;
            std::cout << "Waiting for client connections..." << std::endl;
            
            isRunning = true;
            return acceptClients();
        }

    private:
        bool acceptClients() {
            sockaddr_in clientAddr;
            int addrLen = sizeof(clientAddr);
            
            clientSocket = accept(serverSocket, (sockaddr*)&clientAddr, &addrLen);
            if (clientSocket == INVALID_SOCKET) {
                Utils::printError("Accept failed");
                return false;
            }

            std::cout << "Client connected successfully!" << std::endl;
            
            // 处理客户端消息
            while (isRunning && processMessage()) {
                // 继续处理消息
            }
            
            return true;
        }

        bool processMessage() {
            char buffer[BUFFER_SIZE];
            int result = recv(clientSocket, buffer, BUFFER_SIZE, 0);
            
            if (result <= 0) {
                std::cout << "Client disconnected. Error code: " << WSAGetLastError() << std::endl;
                return false;
            }

            MessageHeader* msg = reinterpret_cast<MessageHeader*>(buffer);
            
            switch (msg->msgID) {
                case MessageType::FILENAME:
                    return handleDownloadRequest(msg);
                case MessageType::SENDFILE:
                    return sendFile();
                case MessageType::DELETE_FILE:
                    return handleDeleteFile(msg);
                case MessageType::CREATE_DIRECTORY:
                    return handleCreateDirectory(msg);
                case MessageType::UPLOAD_FILENAME:
                    return handleUploadRequest(msg);
                case MessageType::CHANGE_PATH:
                    return handleChangePath(msg);
                case MessageType::UPLOAD_READY:
                    return handleUploadData(msg);
                case MessageType::SUCCESS:
                    return sendSuccessResponse();
                case MessageType::END_SESSION:
                    std::cout << "Client ended session" << std::endl;
                    return false;
                case MessageType::CHAT_MESSAGE:
                    return handleChatMode(msg);
                case MessageType::CHAT_END:
                    std::cout << "Client ended chat" << std::endl;
                    return false;
                default:
                    std::cout << "Unknown message type received" << std::endl;
                    return true;
            }
        }

        bool handleDownloadRequest(MessageHeader* msg) {
            std::string filename = msg->fileInfo.fileName;
            std::string fullPath = currentPath + filename;
            
            std::cout << "Download request for: " << filename << std::endl;
            
            std::ifstream file(fullPath, std::ios::binary | std::ios::ate);
            if (!file.is_open()) {
                std::cout << "File not found: " << filename << std::endl;
                MessageHeader response;
                response.msgID = MessageType::OPENFILE_FAILED;
                send(clientSocket, (char*)&response, sizeof(MessageHeader), 0);
                return true;
            }

            fileSize = file.tellg();
            file.seekg(0, std::ios::beg);
            
            fileBuffer = std::make_unique<char[]>(fileSize + 1);
            file.read(fileBuffer.get(), fileSize);
            fileBuffer[fileSize] = '\0';
            file.close();

            // 发送文件大小信息
            MessageHeader response;
            response.msgID = MessageType::FILESIZE;
            response.fileInfo.fileSize = static_cast<int>(fileSize);
            strcpy(response.fileInfo.fileName, Utils::getFileName(filename).c_str());
            
            return send(clientSocket, (char*)&response, sizeof(MessageHeader), 0) != SOCKET_ERROR;
        }

        bool sendFile() {
            MessageHeader msg;
            msg.msgID = MessageType::READY_READ;

            for (size_t i = 0; i < fileSize; i += PACKET_SIZE) {
                msg.packet.startPos = static_cast<int>(i);
                
                if (i + PACKET_SIZE > fileSize) {
                    msg.packet.size = static_cast<int>(fileSize - i);
                } else {
                    msg.packet.size = PACKET_SIZE;
                }
                
                memcpy(msg.packet.buffer, fileBuffer.get() + i, msg.packet.size);
                
                if (send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0) == SOCKET_ERROR) {
                    Utils::printError("Send file failed");
                    return false;
                }
            }
            
            return true;
        }

        bool handleDeleteFile(MessageHeader* msg) {
            std::string filename = msg->fileInfo.fileName;
            std::string fullPath = currentPath + filename;
            
            if (std::filesystem::remove(fullPath)) {
                std::cout << "File deleted successfully: " << filename << std::endl;
                return sendSuccessResponse();
            } else {
                std::cout << "Failed to delete file: " << filename << std::endl;
                MessageHeader response;
                response.msgID = MessageType::OPERATION_FAILED;
                return send(clientSocket, (char*)&response, sizeof(MessageHeader), 0) != SOCKET_ERROR;
            }
        }

        bool handleCreateDirectory(MessageHeader* msg) {
            std::string dirPath = msg->dirInfo.dirPath;
            
            try {
                if (std::filesystem::create_directories(dirPath)) {
                    std::cout << "Directory created: " << dirPath << std::endl;
                    return sendSuccessResponse();
                } else {
                    std::cout << "Failed to create directory: " << dirPath << std::endl;
                    MessageHeader response;
                    response.msgID = MessageType::OPERATION_FAILED;
                    return send(clientSocket, (char*)&response, sizeof(MessageHeader), 0) != SOCKET_ERROR;
                }
            } catch (const std::exception& e) {
                std::cout << "Directory creation error: " << e.what() << std::endl;
                MessageHeader response;
                response.msgID = MessageType::OPERATION_FAILED;
                return send(clientSocket, (char*)&response, sizeof(MessageHeader), 0) != SOCKET_ERROR;
            }
        }

        bool handleUploadRequest(MessageHeader* msg) {
            clientFileName = msg->fileInfo.fileName;
            fileSize = msg->fileInfo.fileSize;
            
            fileBuffer = std::make_unique<char[]>(fileSize + 1);
            if (!fileBuffer) {
                std::cout << "Memory allocation failed" << std::endl;
                return false;
            }

            MessageHeader response;
            response.msgID = MessageType::UPLOAD_FILE;
            return send(clientSocket, (char*)&response, sizeof(MessageHeader), 0) != SOCKET_ERROR;
        }

        bool handleUploadData(MessageHeader* msg) {
            if (!fileBuffer) {
                return false;
            }

            int startPos = msg->packet.startPos;
            int size = msg->packet.size;
            
            memcpy(fileBuffer.get() + startPos, msg->packet.buffer, size);
            
            if (startPos + size >= static_cast<int>(fileSize)) {
                // 文件接收完成，写入磁盘
                std::string fullPath = currentPath + clientFileName;
                std::ofstream file(fullPath, std::ios::binary);
                
                if (file.is_open()) {
                    file.write(fileBuffer.get(), fileSize);
                    file.close();
                    std::cout << "File uploaded successfully: " << clientFileName << std::endl;
                    fileBuffer.reset();
                    return sendSuccessResponse();
                } else {
                    std::cout << "Failed to write uploaded file" << std::endl;
                    return false;
                }
            }
            
            return true;
        }

        bool handleChangePath(MessageHeader* msg) {
            std::string newPath = msg->fileInfo.filePath;
            if (!newPath.empty() && newPath.back() != '\\') {
                newPath += "\\";
            }
            
            if (std::filesystem::exists(newPath)) {
                currentPath = newPath;
                std::cout << "Path changed to: " << currentPath << std::endl;
                return sendSuccessResponse();
            } else {
                std::cout << "Invalid path: " << newPath << std::endl;
                MessageHeader response;
                response.msgID = MessageType::OPERATION_FAILED;
                return send(clientSocket, (char*)&response, sizeof(MessageHeader), 0) != SOCKET_ERROR;
            }
        }

        bool handleChatMode(MessageHeader* msg) {
            std::cout << "Client: " << msg->chat.message << std::endl;
            
            // 简化的聊天模式 - 服务器直接回复
            std::string reply;
            std::cout << "Server: ";
            std::getline(std::cin, reply);
            
            if (reply == "exit") {
                MessageHeader response;
                response.msgID = MessageType::CHAT_END;
                send(clientSocket, (char*)&response, sizeof(MessageHeader), 0);
                return false;
            }
            
            MessageHeader response;
            response.msgID = MessageType::CHAT_MESSAGE;
            strncpy(response.chat.message, reply.c_str(), PACKET_SIZE - 1);
            response.chat.message[PACKET_SIZE - 1] = '\0';
            
            return send(clientSocket, (char*)&response, sizeof(MessageHeader), 0) != SOCKET_ERROR;
        }

        bool sendSuccessResponse() {
            MessageHeader response;
            response.msgID = MessageType::SUCCESS;
            return send(clientSocket, (char*)&response, sizeof(MessageHeader), 0) != SOCKET_ERROR;
        }

        void cleanup() {
            if (clientSocket != INVALID_SOCKET) {
                closesocket(clientSocket);
                clientSocket = INVALID_SOCKET;
            }
            if (serverSocket != INVALID_SOCKET) {
                closesocket(serverSocket);
                serverSocket = INVALID_SOCKET;
            }
            SocketManager::cleanup();
        }
    };
}

int main() {
    using namespace FTP;
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    
    FTPServer server;
    if (!server.start()) {
        std::cerr << "Failed to start server" << std::endl;
        return 1;
    }
    
    return 0;
}