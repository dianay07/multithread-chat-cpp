#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>
#include <mutex>

#include "../Common/packet.h"

#pragma comment(lib, "ws2_32.lib")

constexpr int PORT = 9000;

// ──────────────────────────────────────────────────────────────────────────
//  [Step 4] 전역 공유 자원
//
//  ClientInfo : 소켓과 닉네임을 묶은 구조체.
//    IOCP 확장 시 이 구조체에 OVERLAPPED, send 큐, 룸 ID 등을 추가한다.
//
//  gClients   : 현재 접속 중인 클라이언트 목록.
//  gMutex     : gClients 접근 보호용 뮤텍스 (Step 3 동일 역할).
// ──────────────────────────────────────────────────────────────────────────
struct ClientInfo
{
    SOCKET      sock;
    std::string nickname;
};
std::vector<ClientInfo> gClients;
std::mutex              gMutex;

// ──────────────────────────────────────────────────────────────────────────
//  broadcast
//  sender를 제외한 모든 접속자에게 직렬화된 패킷을 전송한다.
//
//  [Step 4 변경] 인자를 raw 버퍼에서 vector<char> 로 변경.
//    serialize() 결과를 그대로 넘기므로 재직렬화 비용이 없다.
// ──────────────────────────────────────────────────────────────────────────
void broadcast(SOCKET sender, const std::vector<char>& packet)
{
    std::lock_guard<std::mutex> lock(gMutex);
    for (const ClientInfo& ci : gClients)
    {
        if (ci.sock != sender)
            send(ci.sock, packet.data(), static_cast<int>(packet.size()), 0);
    }
}

// ──────────────────────────────────────────────────────────────────────────
//  clientHandler
//  클라이언트 1개를 전담 처리하는 함수. std::thread 위에서 실행.
//
//  [Step 4] 2-pass recv 패턴 적용
//    1) recvAll(헤더 4 bytes) → 패킷 타입과 바디 크기 확인
//    2) recvAll(바디 length bytes) → 실제 데이터 수신
//    TCP 스트림 특성상 한 번의 recv 로 전체가 오지 않을 수 있으므로
//    recvAll 헬퍼로 원하는 크기가 채워질 때까지 반복 수신한다.
// ──────────────────────────────────────────────────────────────────────────
void clientHandler(SOCKET clientSock, std::string clientIP)
{
    std::cout << "[SERVER] Connection from " << clientIP << "\n";

    // ── [1] JOIN 수신 (최초 1회) ──────────────────────────────────────────
    char hdrBuf[HEADER_SIZE]{};
    if (!recvAll(clientSock, hdrBuf, HEADER_SIZE))
    {
        std::cout << "[SERVER] " << clientIP << " disconnected before JOIN.\n";
        closesocket(clientSock);
        return;
    }

    PacketHeader hdr = deserializeHeader(hdrBuf);
    if (static_cast<PacketType>(hdr.type) != PacketType::JOIN || hdr.length == 0
        || hdr.length > MAX_NICKNAME_LEN)
    {
        auto err = serialize(PacketType::ERR, "Invalid JOIN packet.");
        send(clientSock, err.data(), static_cast<int>(err.size()), 0);
        closesocket(clientSock);
        return;
    }

    std::string nickname(hdr.length, '\0');
    if (!recvAll(clientSock, nickname.data(), hdr.length))
    {
        closesocket(clientSock);
        return;
    }

    // 닉네임 중복 검사 + 등록 (락 안에서 원자적으로 처리 — TOCTOU 방지)
    {
        std::lock_guard<std::mutex> lock(gMutex);
        for (const auto& ci : gClients)
        {
            if (ci.nickname == nickname)
            {
                // 중복 — 어떤 닉네임이 충돌했는지 명시해 클라이언트가 인지하도록 한다.
                auto err = serialize(PacketType::ERR,
                    "Nickname '" + nickname + "' is already in use.");
                send(clientSock, err.data(), static_cast<int>(err.size()), 0);
                closesocket(clientSock);
                return;
            }
        }
        gClients.push_back({ clientSock, nickname });
    }

    std::cout << "[SERVER] '" << nickname << "' joined. Clients online: "
              << gClients.size() << "\n";

    // 입장 알림 브로드캐스트 (JOIN한 본인 제외)
    auto joinMsg = serialize(PacketType::CHAT, nickname + " has joined.");
    broadcast(clientSock, joinMsg);

    // ── [2] 채팅 루프 ─────────────────────────────────────────────────────
    while (true)
    {
        if (!recvAll(clientSock, hdrBuf, HEADER_SIZE))
            break;

        hdr = deserializeHeader(hdrBuf);

        if (hdr.length > MAX_BODY_LEN)
        {
            auto err = serialize(PacketType::ERR, "Message too long.");
            send(clientSock, err.data(), static_cast<int>(err.size()), 0);
            break;
        }

        std::string body(hdr.length, '\0');
        if (hdr.length > 0 && !recvAll(clientSock, body.data(), hdr.length))
            break;

        if (static_cast<PacketType>(hdr.type) != PacketType::CHAT)
            continue;   // 예상치 못한 타입은 무시

        std::cout << "[RECV from " << nickname << "] " << body << "\n";

        // 발신자 닉네임을 접두사로 붙여 브로드캐스트
        auto chatMsg = serialize(PacketType::CHAT, "[" + nickname + "] " + body);
        broadcast(clientSock, chatMsg);
    }

    // ── [3] 종료 처리 ─────────────────────────────────────────────────────
    // 퇴장 알림을 먼저 브로드캐스트한 뒤 목록에서 제거한다.
    auto leaveMsg = serialize(PacketType::LEAVE, nickname + " has left.");
    broadcast(clientSock, leaveMsg);

    {
        std::lock_guard<std::mutex> lock(gMutex);
        gClients.erase(
            std::remove_if(gClients.begin(), gClients.end(),
                [clientSock](const ClientInfo& ci) { return ci.sock == clientSock; }),
            gClients.end());
    }

    std::cout << "[SERVER] '" << nickname << "' disconnected. Clients online: "
              << gClients.size() << "\n";

    closesocket(clientSock);
}

int main()
{
    // 1. WSAStartup
    WSADATA wsaData;
    int ret = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (ret != 0)
    {
        std::cerr << "[ERROR] WSAStartup failed: " << ret << "\n";
        return 1;
    }
    std::cout << "[SERVER] Winsock initialized.\n";

    // 2. socket()
    SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == INVALID_SOCKET)
    {
        std::cerr << "[ERROR] socket() failed: " << WSAGetLastError() << "\n";
        WSACleanup();
        return 1;
    }
    std::cout << "[SERVER] Socket created.\n";

    // 3. bind()
    sockaddr_in serverAddr{};
    serverAddr.sin_family      = AF_INET;
    serverAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    serverAddr.sin_port        = htons(static_cast<u_short>(PORT));

    if (bind(listenSock, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR)
    {
        std::cerr << "[ERROR] bind() failed: " << WSAGetLastError() << "\n";
        closesocket(listenSock);
        WSACleanup();
        return 1;
    }
    std::cout << "[SERVER] Bound to port " << PORT << ".\n";

    // 4. listen()
    if (listen(listenSock, SOMAXCONN) == SOCKET_ERROR)
    {
        std::cerr << "[ERROR] listen() failed: " << WSAGetLastError() << "\n";
        closesocket(listenSock);
        WSACleanup();
        return 1;
    }
    std::cout << "[SERVER] Listening on port " << PORT << "... waiting for connections.\n";

    // 5. accept 루프 + 스레드 생성
    while (true)
    {
        sockaddr_in clientAddr{};
        int clientAddrLen = static_cast<int>(sizeof(clientAddr));
        SOCKET clientSock = accept(listenSock,
                                   reinterpret_cast<sockaddr*>(&clientAddr),
                                   &clientAddrLen);
        if (clientSock == INVALID_SOCKET)
        {
            std::cerr << "[ERROR] accept() failed: " << WSAGetLastError() << "\n";
            continue;
        }

        char clientIP[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &clientAddr.sin_addr, clientIP, sizeof(clientIP));

        std::thread t(clientHandler, clientSock, std::string(clientIP));
        t.detach();
    }

    closesocket(listenSock);
    WSACleanup();
    std::cout << "[SERVER] Shutdown complete.\n";
    return 0;
}
