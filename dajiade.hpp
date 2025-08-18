#pragma once
#include <iostream>
#include <string>
#include <vector>
#include <memory>
#include <thread>
#include <mutex>
#include <fstream>
#include <filesystem>
#include <cstring>
#include <WinSock2.h>
#include <windows.h>
#include <conio.h>

#pragma comment(lib, "ws2_32.lib")
#pragma warning(disable: 4996)

namespace FTP {
    // 常量定义
    const int SERVER_PORT = 8888;
    const int BUFFER_SIZE = 10240;
    const int PACKET_SIZE = BUFFER_SIZE - sizeof(int) * 3;
    const int MAX_FILENAME = 256;
    const int MY_MAX_PATH = 1024;

    // 消息类型枚举
    enum class MessageType : int {
        FILENAME = 1,           // 请求下载文件
        FILESIZE = 2,           // 发送文件大小
        READY_READ = 3,         // 准备读取文件
        SENDFILE = 4,           // 发送文件数据
        SUCCESS = 5,            // 操作成功
        OPENFILE_FAILED = 6,    // 文件打开失败
        END_SESSION = 7,        // 结束会话
        CHAT_END = 10,          // 结束聊天
        CHAT_MESSAGE = 11,      // 聊天消息
        CREATE_DIRECTORY = 12,  // 创建目录
        OPERATION_SUCCESS = 13, // 操作成功回复
        OPERATION_FAILED = 14,  // 操作失败回复
        DELETE_FILE = 15,       // 删除文件
        CHANGE_PATH = 17,       // 改变路径
        UPLOAD_FILENAME = 18,   // 上传文件第一步
        UPLOAD_FILE = 19,       // 上传文件第二步
        UPLOAD_READY = 20       // 上传准备完成
    };

    // 消息头结构体
    #pragma pack(1)
    struct MessageHeader {
        MessageType msgID;
        
        union {
            struct {
                char fileName[MAX_FILENAME];
                int fileSize;
                char filePath[MY_MAX_PATH];
                int pathSize;
            } fileInfo;
            
            struct {
                char dirPath[MY_MAX_PATH];
            } dirInfo;
            
            struct {
                int startPos;
                int size;
                char buffer[PACKET_SIZE];
            } packet;
            
            struct {
                char message[PACKET_SIZE];
            } chat;
        };
        
        MessageHeader() : msgID(MessageType::SUCCESS) {
            memset(this, 0, sizeof(MessageHeader));
        }
    };
    #pragma pack()

    // 工具函数
    class Utils {
    public:
        static void clearScreen() {
            system("cls");
        }
        
        static void pressAnyKey() {
            std::cout << "\nPress Any Key To Continue: ";
            _getch();
        }
        
        static std::string getFileName(const std::string& fullPath) {
            std::filesystem::path path(fullPath);
            return path.filename().string();
        }
        
        static bool fileExists(const std::string& filename) {
            return std::filesystem::exists(filename);
        }
        
        static size_t getFileSize(const std::string& filename) {
            if (std::filesystem::exists(filename)) {
                return std::filesystem::file_size(filename);
            }
            return 0;
        }
        
        static void printError(const std::string& msg) {
            std::cerr << "[ERROR] " << msg << " - Code: " << WSAGetLastError() << std::endl;
        }
    };

    // Socket管理类
    class SocketManager {
    public:
        static bool initialize() {
            WSADATA wsaData;
            return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0;
        }
        
        static void cleanup() {
            WSACleanup();
        }
    };
}