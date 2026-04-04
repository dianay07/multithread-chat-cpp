#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>   // Winsock2 API (socket, bind, listen, ...)
#include <ws2tcpip.h>   // inet_ntop, inet_pton 등 최신 IP 유틸리티
#include <iostream>
#include <string>
#include <thread>       // std::thread — C++11 표준 스레드 라이브러리

// #pragma comment 는 링커에게 라이브러리를 추가하라는 MSVC 전용 지시자.
// vcxproj의 AdditionalDependencies 에도 ws2_32.lib 이 설정되어 있다.
#pragma comment(lib, "ws2_32.lib")

constexpr int PORT        = 9000;   // 서버가 수신 대기할 포트
constexpr int BUFFER_SIZE = 1024;   // recv 버퍼 크기 (바이트)

// ──────────────────────────────────────────────────────────────────────────
//  clientHandler
//  [Step 2] 클라이언트 1개를 전담 처리하는 함수.
//  이 함수는 std::thread 위에서 실행된다.
//
//  [CS 개념] 스레드(Thread)란?
//    프로세스 내에서 독립적으로 실행되는 최소 실행 단위.
//    같은 프로세스의 스레드들은 힙(heap), 전역 변수, 소켓 등 자원을 공유하지만
//    스택(stack)과 레지스터는 스레드마다 개별로 가진다.
//    → 각 클라이언트 소켓은 이 함수의 매개변수(스택)로 복사되어 독립 소유됨.
// ──────────────────────────────────────────────────────────────────────────
void clientHandler(SOCKET clientSock, std::string clientIP)
{
    std::cout << "[SERVER] Thread started for " << clientIP << "\n";

    // recv() / send() 루프 — 에코 처리
    //    recv() 반환값
    //      > 0  : 수신한 바이트 수
    //      == 0 : 클라이언트가 연결을 정상 종료 (FIN 수신)
    //      < 0  : 소켓 에러
    //
    //    TCP는 스트림 기반이므로 send() 한 번이 반드시
    //    recv() 한 번에 대응되지 않는다 (패킷 단편화 가능).
    char buf[BUFFER_SIZE]{};
    while (true)
    {
        int recvLen = recv(clientSock, buf, BUFFER_SIZE - 1, 0);
        if (recvLen == 0)
        {
            std::cout << "[SERVER] " << clientIP << " disconnected gracefully.\n";
            break;
        }
        if (recvLen < 0)
        {
            std::cerr << "[ERROR] recv() failed for " << clientIP
                      << ": " << WSAGetLastError() << "\n";
            break;
        }

        buf[recvLen] = '\0';
        std::cout << "[RECV from " << clientIP << "] " << buf;

        // 에코: 수신한 데이터를 그대로 돌려보낸다
        send(clientSock, buf, recvLen, 0);
    }

    // 소켓 닫기
    //    closesocket(): 소켓 핸들 해제, 상대방에게 FIN 전송
    closesocket(clientSock);
    std::cout << "[SERVER] Thread ended for " << clientIP << "\n";

    // [스레드 생명주기]
    //    함수가 return 되면 이 스레드는 자동으로 소멸하고 자원이 반환된다.
}

int main()
{
    // 1. WSAStartup
    //    Winsock 라이브러리 초기화. Windows 소켓 API 사용 전
    //    반드시 한 번 호출
    //    MAKEWORD(2, 2) = Winsock 버전 2.2 요청.
    WSADATA wsaData;
    int ret = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (ret != 0)
    {
        std::cerr << "[ERROR] WSAStartup failed: " << ret << "\n";
        return 1;
    }
    std::cout << "[SERVER] Winsock initialized.\n";

    //  socket()
    //    통신에 사용할 소켓 핸들(파일 디스크립터)을 생성
    //    AF_INET    = IPv4 주소 체계
    //    SOCK_STREAM = 연결형, 순서 보장, 신뢰성 있는 스트림 (= TCP)
    //    IPPROTO_TCP = TCP 프로토콜 명시
    SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == INVALID_SOCKET)
    {
        std::cerr << "[ERROR] socket() failed: " << WSAGetLastError() << "\n";
        WSACleanup();
        return 1;
    }
    std::cout << "[SERVER] Socket created.\n";

    //  bind()
    //    소켓에 IP(INADDR_ANY = 모든 네트워크 인터페이스)와
    //    포트 번호를 묶는다. OS는 이 포트로 수신된 패킷을
    //    이 소켓으로 전달
    //    htonl / htons: host byte order -> network byte order 변환
    //    (네트워크는 빅엔디언, PC는 리틀엔디언이므로 변환 필요)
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

    //  listen()
    //    소켓을 수동 대기(passive) 상태로 전환
    //    OS는 완료된 3-way handshake 연결을 내부 큐에 쌓아두고,
    //    accept() 호출이 올 때까지 보관
    //    SOMAXCONN = OS가 허용하는 최대 대기 큐 크기.
    if (listen(listenSock, SOMAXCONN) == SOCKET_ERROR)
    {
        std::cerr << "[ERROR] listen() failed: " << WSAGetLastError() << "\n";
        closesocket(listenSock);
        WSACleanup();
        return 1;
    }
    std::cout << "[SERVER] Listening on port " << PORT << "... waiting for connections.\n";

    // ──────────────────────────────────────────────────────────────────────
    //  [Step 2] accept 루프 + 스레드 생성
    //
    //  [CS 개념] accept() 루프
    //    accept()는 완료된 연결 하나를 꺼내 새 소켓을 반환하고 블로킹 해제.
    //    루프 안에서 반복 호출하면 다음 클라이언트를 계속 받을 수 있다.
    //
    //  [CS 개념] std::thread + detach()
    //    join()  : 해당 스레드가 끝날 때까지 현재 스레드(main)가 대기.
    //              → join을 쓰면 main이 블로킹되어 다음 accept()를 호출할 수 없다.
    //    detach(): 스레드를 현재 스레드와 분리해 독립적으로 실행.
    //              main은 즉시 다음 accept()로 복귀할 수 있다.
    //              detach된 스레드는 clientHandler 함수가 return될 때 자동 소멸.
    // ──────────────────────────────────────────────────────────────────────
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
            continue;   // 한 연결 실패가 서버 전체를 중단시키지 않도록 continue
        }

        char clientIP[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &clientAddr.sin_addr, clientIP, sizeof(clientIP));
        std::cout << "[SERVER] Client connected from " << clientIP << "\n";

        // 새 스레드를 생성해 clientHandler에게 소켓을 넘기고 detach
        std::thread t(clientHandler, clientSock, std::string(clientIP));
        t.detach();
    }

    //  소켓 닫기 및 Winsock 정리
    //    (실제로는 Ctrl+C로 서버를 종료하므로 여기까지 도달하지 않지만
    //     코드 완결성을 위해 유지)
    closesocket(listenSock);
    WSACleanup();
    std::cout << "[SERVER] Shutdown complete.\n";
    return 0;
}
