#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <string>
#include <thread>
#include <atomic>

#include "../Common/packet.h"

#pragma comment(lib, "ws2_32.lib")

constexpr int  PORT        = 9000;
constexpr char SERVER_IP[] = "127.0.0.1";

// 연결 상태 플래그 — send 루프와 recv 스레드가 공유
std::atomic<bool> gRunning{ true };

// ──────────────────────────────────────────────────────────────────────────
//  recvLoop
//  별도 스레드에서 실행되며 서버로부터 오는 패킷을 계속 수신해 출력.
//
//  [Step 4] 2-pass recv 패턴 적용
//    1) recvAll(헤더 4 bytes) → 패킷 타입과 바디 길이 파악
//    2) recvAll(바디 length bytes) → 실제 내용 수신
//    이후 PacketType에 따라 출력 형식을 분기한다.
// ──────────────────────────────────────────────────────────────────────────
void recvLoop(SOCKET sock)
{
    char hdrBuf[HEADER_SIZE]{};

    while (gRunning)
    {
        // 1) 헤더 수신
        if (!recvAll(sock, hdrBuf, HEADER_SIZE))
        {
            if (gRunning)
                std::cout << "\n[CLIENT] Server closed connection.\n";
            gRunning = false;
            break;
        }

        PacketHeader hdr = deserializeHeader(hdrBuf);

        // 2) 바디 수신
        std::string body(hdr.length, '\0');
        if (hdr.length > 0 && !recvAll(sock, body.data(), hdr.length))
        {
            if (gRunning)
                std::cout << "\n[CLIENT] Server closed connection.\n";
            gRunning = false;
            break;
        }

        // 3) 타입별 출력
        switch (static_cast<PacketType>(hdr.type))
        {
        case PacketType::CHAT:
            std::cout << "\n[MSG] " << body << "\n> Input Message :  ";
            break;
        case PacketType::LEAVE:
            std::cout << "\n[LEAVE] " << body << "\n> Input Message :  ";
            break;
        case PacketType::ERR:
            std::cout << "\n[ERROR] " << body << "\n";
            gRunning = false;
            break;
        default:
            break;
        }
    }
}

int main()
{
    // WSAStartup
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        std::cerr << "[ERROR] WSAStartup failed.\n";
        return 1;
    }

    // socket()
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET)
    {
        std::cerr << "[ERROR] socket() failed: " << WSAGetLastError() << "\n";
        WSACleanup();
        return 1;
    }

    // connect()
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

    // ── [1] 닉네임 입력 + JOIN 전송 ──────────────────────────────────────
    std::string nickname;
    while (true)
    {
        std::cout << "Enter nickname (max " << MAX_NICKNAME_LEN << " chars): ";
        if (!std::getline(std::cin, nickname))
        {
            closesocket(sock);
            WSACleanup();
            return 0;
        }

        if (nickname.empty())
        {
            std::cout << "[CLIENT] Nickname cannot be empty.\n";
            continue;
        }
        if (static_cast<int>(nickname.size()) > MAX_NICKNAME_LEN)
        {
            std::cout << "[CLIENT] Nickname too long (max " << MAX_NICKNAME_LEN << ").\n";
            continue;
        }
        break;
    }

    // JOIN 패킷 전송
    auto joinPkt = serialize(PacketType::JOIN, nickname);
    send(sock, joinPkt.data(), static_cast<int>(joinPkt.size()), 0);

    // ── [2] recv 스레드 시작 ─────────────────────────────────────────────
    // 메인 스레드는 send 전담, recv 스레드는 수신 전담.
    // JOIN 결과(ERROR 포함)도 recv 스레드에서 처리된다.
    std::thread t(recvLoop, sock);
    t.detach();

    std::cout << "[CLIENT] Joined as '" << nickname << "'. Type a message and press Enter. Type 'quit' to exit.\n\n";

    // ── [3] 채팅 send 루프 ───────────────────────────────────────────────
    std::string line;
    while (gRunning)
    {
        std::cout << "> Input Message :  ";
        if (!std::getline(std::cin, line))
            break;  // EOF (Ctrl+Z)

        if (!gRunning)
            break;  // recv 스레드가 ERROR 등으로 종료한 경우

        if (line == "quit")
            break;

        if (line.empty())
            continue;

        auto chatPkt = serialize(PacketType::CHAT, line);
        send(sock, chatPkt.data(), static_cast<int>(chatPkt.size()), 0);
    }

    // 정리
    gRunning = false;
    closesocket(sock);
    WSACleanup();
    std::cout << "[CLIENT] Disconnected.\n";
    return 0;
}
