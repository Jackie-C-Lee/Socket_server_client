#include "dajiade.hpp"
#include <windows.h>

namespace FTP {
    class FTPClient {
    private:
        SOCKET clientSocket;
        std::unique_ptr<char[]> fileBuffer;
        size_t fileSize;
        std::string downloadFileName;
        bool isConnected;

    public:
        FTPClient() : clientSocket(INVALID_SOCKET), fileSize(0), isConnected(false) {}

        ~FTPClient() {
            disconnect();
        }

        bool connect() {
            if (!SocketManager::initialize()) {
                Utils::printError("WSAStartup failed");
                return false;
            }

            clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (clientSocket == INVALID_SOCKET) {
                Utils::printError("Socket creation failed");
                return false;
            }

            sockaddr_in serverAddr;
            serverAddr.sin_family = AF_INET;
            serverAddr.sin_port = htons(SERVER_PORT);
            serverAddr.sin_addr.S_un.S_addr = inet_addr("127.0.0.1");

            if (::connect(clientSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) != 0) {
                Utils::printError("Connection failed");
                return false;
            }

            std::cout << "Connected to server successfully!" << std::endl;
            isConnected = true;
            return true;
        }

        void run() {
            if (!isConnected) {
                std::cout << "Not connected to server!" << std::endl;
                return;
            }

            showMainMenu();
        }

    private:
        void showMainMenu() {
            char choice;
            while (isConnected) {
                Utils::clearScreen();
                std::cout << "=== FTP Client ===" << std::endl;
                std::cout << "a: Chat with server" << std::endl;
                std::cout << "b: Download file" << std::endl;
                std::cout << "c: Exit" << std::endl;
                std::cout << "d: Delete file" << std::endl;
                std::cout << "e: Change directory path" << std::endl;
                std::cout << "f: List files (local only)" << std::endl;
                std::cout << "g: Create directory" << std::endl;
                std::cout << "h: Upload file" << std::endl;
                std::cout << "Enter your choice: ";

                do {
                    choice = _getch();
                } while (choice < 'a' || choice > 'h');

                Utils::clearScreen();
                processChoice(choice);
                
                if (choice != 'c') {
                    Utils::pressAnyKey();
                }
            }
        }

        void processChoice(char choice) {
            switch (choice) {
                case 'a':
                    startChat();
                    break;
                case 'b':
                    downloadFile();
                    break;
                case 'c':
                    exitClient();
                    break;
                case 'd':
                    deleteFile();
                    break;
                case 'e':
                    changePath();
                    break;
                case 'f':
                    listLocalFiles();
                    break;
                case 'g':
                    createDirectory();
                    break;
                case 'h':
                    uploadFile();
                    break;
            }
        }

        void downloadFile() {
            std::string filename;
            std::cout << "Enter filename to download: ";
            std::getline(std::cin, filename);

            MessageHeader msg;
            msg.msgID = MessageType::FILENAME;
            strncpy(msg.fileInfo.fileName, filename.c_str(), MAX_FILENAME - 1);
            msg.fileInfo.fileName[MAX_FILENAME - 1] = '\0';

            if (send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0) == SOCKET_ERROR) {
                Utils::printError("Send failed");
                return;
            }

            // 等待服务器响应并处理文件下载
            while (processResponse()) {
                // 继续处理响应直到完成
            }
        }

        void uploadFile() {
            std::string filename;
            std::cout << "Enter filename to upload: ";
            std::getline(std::cin, filename);

            if (!Utils::fileExists(filename)) {
                std::cout << "File not found: " << filename << std::endl;
                return;
            }

            size_t fileSize = Utils::getFileSize(filename);
            std::ifstream file(filename, std::ios::binary);
            if (!file.is_open()) {
                std::cout << "Cannot open file: " << filename << std::endl;
                return;
            }

            auto buffer = std::make_unique<char[]>(fileSize + 1);
            file.read(buffer.get(), fileSize);
            buffer[fileSize] = '\0';
            file.close();

            // 发送上传请求
            MessageHeader msg;
            msg.msgID = MessageType::UPLOAD_FILENAME;
            strncpy(msg.fileInfo.fileName, Utils::getFileName(filename).c_str(), MAX_FILENAME - 1);
            msg.fileInfo.fileName[MAX_FILENAME - 1] = '\0';
            msg.fileInfo.fileSize = static_cast<int>(fileSize);

            if (send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0) == SOCKET_ERROR) {
                Utils::printError("Send upload request failed");
                return;
            }

            // 等待服务器确认并开始传输
            char recvBuffer[BUFFER_SIZE];
            int result = recv(clientSocket, recvBuffer, BUFFER_SIZE, 0);
            if (result > 0) {
                MessageHeader* response = reinterpret_cast<MessageHeader*>(recvBuffer);
                if (response->msgID == MessageType::UPLOAD_FILE) {
                    // 开始发送文件数据
                    sendFileData(buffer.get(), fileSize);
                }
            }
        }

        void sendFileData(const char* data, size_t size) {
            MessageHeader msg;
            msg.msgID = MessageType::UPLOAD_READY;

            for (size_t i = 0; i < size; i += PACKET_SIZE) {
                msg.packet.startPos = static_cast<int>(i);
                
                if (i + PACKET_SIZE > size) {
                    msg.packet.size = static_cast<int>(size - i);
                } else {
                    msg.packet.size = PACKET_SIZE;
                }
                
                memcpy(msg.packet.buffer, data + i, msg.packet.size);
                
                if (send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0) == SOCKET_ERROR) {
                    Utils::printError("Send file data failed");
                    return;
                }
            }
            
            std::cout << "File upload completed!" << std::endl;
        }

        void deleteFile() {
            std::string filename;
            std::cout << "Enter filename to delete: ";
            std::getline(std::cin, filename);

            MessageHeader msg;
            msg.msgID = MessageType::DELETE_FILE;
            strncpy(msg.fileInfo.fileName, filename.c_str(), MAX_FILENAME - 1);
            msg.fileInfo.fileName[MAX_FILENAME - 1] = '\0';

            if (send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0) == SOCKET_ERROR) {
                Utils::printError("Send failed");
                return;
            }

            // 等待服务器响应
            processResponse();
        }

        void createDirectory() {
            std::string dirPath;
            std::cout << "Enter directory path to create: ";
            std::getline(std::cin, dirPath);

            MessageHeader msg;
            msg.msgID = MessageType::CREATE_DIRECTORY;
            strncpy(msg.dirInfo.dirPath, dirPath.c_str(), MAX_PATH - 1);
            msg.dirInfo.dirPath[MAX_PATH - 1] = '\0';

            if (send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0) == SOCKET_ERROR) {
                Utils::printError("Send failed");
                return;
            }

            // 等待服务器响应
            processResponse();
        }

        void changePath() {
            std::string path;
            std::cout << "Enter new path: ";
            std::getline(std::cin, path);

            MessageHeader msg;
            msg.msgID = MessageType::CHANGE_PATH;
            strncpy(msg.fileInfo.filePath, path.c_str(), MAX_PATH - 1);
            msg.fileInfo.filePath[MAX_PATH - 1] = '\0';
            msg.fileInfo.pathSize = static_cast<int>(path.length());

            if (send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0) == SOCKET_ERROR) {
                Utils::printError("Send failed");
                return;
            }

            // 等待服务器响应
            processResponse();
        }

        void listLocalFiles() {
            std::string path;
            std::cout << "Enter path to list (or press Enter for current directory): ";
            std::getline(std::cin, path);
            
            if (path.empty()) {
                path = ".";
            }

            try {
                std::cout << "\nFiles in " << path << ":" << std::endl;
                for (const auto& entry : std::filesystem::directory_iterator(path)) {
                    if (entry.is_regular_file()) {
                        std::cout << "[FILE] " << entry.path().filename().string() << std::endl;
                    } else if (entry.is_directory()) {
                        std::cout << "[DIR]  " << entry.path().filename().string() << std::endl;
                    }
                }
            } catch (const std::exception& e) {
                std::cout << "Error listing files: " << e.what() << std::endl;
            }
        }

        void startChat() {
            std::cout << "=== Chat Mode (type 'exit' to quit) ===" << std::endl;
            std::string message;
            
            while (true) {
                std::cout << "You: ";
                std::getline(std::cin, message);
                
                if (message == "exit") {
                    MessageHeader msg;
                    msg.msgID = MessageType::CHAT_END;
                    send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0);
                    break;
                }

                MessageHeader msg;
                msg.msgID = MessageType::CHAT_MESSAGE;
                strncpy(msg.chat.message, message.c_str(), PACKET_SIZE - 1);
                msg.chat.message[PACKET_SIZE - 1] = '\0';

                if (send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0) == SOCKET_ERROR) {
                    Utils::printError("Send chat message failed");
                    break;
                }

                // 等待服务器回复
                char buffer[BUFFER_SIZE];
                int result = recv(clientSocket, buffer, BUFFER_SIZE, 0);
                if (result > 0) {
                    MessageHeader* response = reinterpret_cast<MessageHeader*>(buffer);
                    if (response->msgID == MessageType::CHAT_MESSAGE) {
                        std::cout << "Server: " << response->chat.message << std::endl;
                    } else if (response->msgID == MessageType::CHAT_END) {
                        std::cout << "Server ended chat." << std::endl;
                        break;
                    }
                }
            }
        }

        bool processResponse() {
            char buffer[BUFFER_SIZE];
            int result = recv(clientSocket, buffer, BUFFER_SIZE, 0);
            
            if (result <= 0) {
                std::cout << "Server disconnected." << std::endl;
                isConnected = false;
                return false;
            }

            MessageHeader* msg = reinterpret_cast<MessageHeader*>(buffer);
            
            switch (msg->msgID) {
                case MessageType::OPENFILE_FAILED:
                    std::cout << "File not found on server!" << std::endl;
                    return false;
                case MessageType::FILESIZE:
                    return handleFileSize(msg);
                case MessageType::READY_READ:
                    return handleFileData(msg);
                case MessageType::SUCCESS:
                    std::cout << "Operation completed successfully!" << std::endl;
                    return false;
                case MessageType::OPERATION_FAILED:
                    std::cout << "Operation failed!" << std::endl;
                    return false;
                default:
                    return true;
            }
        }

        bool handleFileSize(MessageHeader* msg) {
            downloadFileName = msg->fileInfo.fileName;
            fileSize = msg->fileInfo.fileSize;
            
            fileBuffer = std::make_unique<char[]>(fileSize + 1);
            if (!fileBuffer) {
                std::cout << "Memory allocation failed!" << std::endl;
                return false;
            }

            // 告诉服务器准备接收文件
            MessageHeader response;
            response.msgID = MessageType::SENDFILE;
            send(clientSocket, (char*)&response, sizeof(MessageHeader), 0);
            
            return true;
        }

        bool handleFileData(MessageHeader* msg) {
            if (!fileBuffer) {
                return false;
            }

            int startPos = msg->packet.startPos;
            int size = msg->packet.size;
            
            memcpy(fileBuffer.get() + startPos, msg->packet.buffer, size);
            
            if (startPos + size >= static_cast<int>(fileSize)) {
                // 文件接收完成
                std::ofstream file(downloadFileName, std::ios::binary);
                if (file.is_open()) {
                    file.write(fileBuffer.get(), fileSize);
                    file.close();
                    std::cout << "File downloaded successfully: " << downloadFileName << std::endl;
                    
                    // 发送成功消息
                    MessageHeader response;
                    response.msgID = MessageType::SUCCESS;
                    send(clientSocket, (char*)&response, sizeof(MessageHeader), 0);
                    
                    fileBuffer.reset();
                    return false;
                } else {
                    std::cout << "Failed to save downloaded file!" << std::endl;
                    return false;
                }
            }
            
            return true;
        }

        void exitClient() {
            MessageHeader msg;
            msg.msgID = MessageType::END_SESSION;
            send(clientSocket, (char*)&msg, sizeof(MessageHeader), 0);
            
            std::cout << "Goodbye!" << std::endl;
            isConnected = false;
        }

        void disconnect() {
            if (clientSocket != INVALID_SOCKET) {
                closesocket(clientSocket);
                clientSocket = INVALID_SOCKET;
            }
            SocketManager::cleanup();
        }
    };
}

int main() {
    using namespace FTP;
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    
    FTPClient client;
    if (client.connect()) {
        client.run();
    } else {
        std::cerr << "Failed to connect to server" << std::endl;
        return 1;
    }
    
    return 0;
}