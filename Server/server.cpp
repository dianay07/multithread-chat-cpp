#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>   // Winsock2 API (socket, bind, listen, ...)
#include <ws2tcpip.h>   // inet_ntop, inet_pton 등 최신 IP 유틸리티
#include <iostream>
#include <string>

// #pragma comment 는 링커에게 라이브러리를 추가하라는 MSVC 전용 지시자.
// vcxproj의 AdditionalDependencies 에도 ws2_32.lib 이 설정되어 있다.
#pragma comment(lib, "ws2_32.lib")

constexpr int PORT        = 9000;   // 서버가 수신 대기할 포트
constexpr int BUFFER_SIZE = 1024;   // recv 버퍼 크기 (바이트)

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
    std::cout << "[SERVER] Listening on port " << PORT << "... waiting for connection.\n";

    //  accept()
    //    연결 큐에서 완료된 연결 하나를 꺼내 새 소켓을 반환
    //    클라이언트가 올 때까지 이 호출에서 블로킹(대기)
    //    반환된 clientSock 이 실제 데이터 송수신에 사용
    //
    //    [Step 2 예고] 블로킹 accept()를 루프 안에서 반복
    //    clientSock마다 std::thread를 생성해 병렬 처리
    sockaddr_in clientAddr{};
    int clientAddrLen = static_cast<int>(sizeof(clientAddr));
    SOCKET clientSock = accept(listenSock,
                               reinterpret_cast<sockaddr*>(&clientAddr),
                               &clientAddrLen);
    if (clientSock == INVALID_SOCKET)
    {
        std::cerr << "[ERROR] accept() failed: " << WSAGetLastError() << "\n";
        closesocket(listenSock);
        WSACleanup();
        return 1;
    }

    char clientIP[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &clientAddr.sin_addr, clientIP, sizeof(clientIP));
    std::cout << "[SERVER] Client connected from " << clientIP << "\n";

    // 6. recv() / send() 루프 — 에코 처리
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
            std::cout << "[SERVER] Client disconnected gracefully.\n";
            break;
        }
        if (recvLen < 0)
        {
            std::cerr << "[ERROR] recv() failed: " << WSAGetLastError() << "\n";
            break;
        }

        buf[recvLen] = '\0';
        std::cout << "[RECV] " << buf;

        // 에코: 수신한 데이터를 그대로 돌려보낸다
        send(clientSock, buf, recvLen, 0);
    }

    //  소켓 닫기 및 Winsock 정리
    //    closesocket(): 소켓 핸들 해제, 상대방에게 FIN 전송
    //    WSACleanup(): Winsock 라이브러리 참조 카운트 감소 및 해제
    closesocket(clientSock);
    closesocket(listenSock);
    WSACleanup();
    std::cout << "[SERVER] Shutdown complete.\n";
    return 0;
}
