#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <string>
#include <thread>
#include <atomic>

#pragma comment(lib, "ws2_32.lib")

constexpr int  PORT        = 9000;
constexpr char SERVER_IP[] = "127.0.0.1";  // 로컬호스트 (루프백 주소)
constexpr int  BUFFER_SIZE = 1024;

// 연결 상태 플래그 — send 루프와 recv 스레드가 공유
std::atomic<bool> gRunning{ true };

// ──────────────────────────────────────────────────────────────────────────
//  recvLoop
//  별도 스레드에서 실행되며 서버로부터 오는 메세지를 계속 수신해 출력.
//  recv()는 블로킹 호출이므로 메인 스레드(send)와 분리해야
//  send 직후 즉시 다음 입력 대기로 돌아갈 수 있다.
// ──────────────────────────────────────────────────────────────────────────
void recvLoop(SOCKET sock)
{
    char buf[BUFFER_SIZE]{};
    while (gRunning)
    {
        int recvLen = recv(sock, buf, BUFFER_SIZE - 1, 0);
        if (recvLen <= 0)
        {
            std::cout << "[CLIENT] Server closed connection.\n";
            gRunning = false;
            break;
        }
        buf[recvLen] = '\0';
        std::cout << "[ECHO] " << buf;
    }
}

int main()
{
    // WSAStartup - Winsock 초기화
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        std::cerr << "[ERROR] WSAStartup failed.\n";
        return 1;
    }

    // socket() - TCP 소켓 생성
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET)
    {
        std::cerr << "[ERROR] socket() failed: " << WSAGetLastError() << "\n";
        WSACleanup();
        return 1;
    }

    // connect()
    //    3-way handshake를 통해 서버와 TCP 연결을 맺는다.
    //    연결이 완료되기 전까지 이 호출에서 블로킹.
    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port   = htons(static_cast<u_short>(PORT));
    inet_pton(AF_INET, SERVER_IP, &serverAddr.sin_addr);

    if (connect(sock, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR)
    {
        std::cerr << "[ERROR] connect() failed: " << WSAGetLastError() << "\n";
        closesocket(sock);
        WSACleanup();
        return 1;
    }
    std::cout << "[CLIENT] Connected to " << SERVER_IP << ":" << PORT << "\n";
    std::cout << "[CLIENT] Type a message and press Enter. Type 'quit' to exit.\n\n";

    // recv를 별도 스레드로 분리
    //    메인 스레드는 send만 담당 → send 후 즉시 다음 입력 대기 가능
    //    recv 스레드는 서버에서 오는 메세지를 계속 수신해 출력
    std::thread t(recvLoop, sock);
    t.detach();

    // 입력 -> send 루프
    //    표준 입력에서 한 줄을 읽어 서버로 전송.
    //    recv는 별도 스레드가 처리하므로 이 루프는 블로킹 없이 반복된다.
    std::string line;
    while (gRunning)
    {
        std::cout << "> Input Message :  ";
        if (!std::getline(std::cin, line))
            return 0;  // EOF (Ctrl+Z)

        if (line == "quit")
            break;

        if (line.empty())
            continue;

        // 개행 문자를 포함해 전송 (서버 출력 형식 맞춤)
        line += "\n";
        send(sock, line.c_str(), static_cast<int>(line.size()), 0);
    }

    // 정리
    closesocket(sock);
    WSACleanup();
    std::cout << "[CLIENT] Disconnected.\n";
    return 0;
}
