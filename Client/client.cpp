#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <string>

#pragma comment(lib, "ws2_32.lib")

constexpr int  PORT        = 9000;
constexpr char SERVER_IP[] = "127.0.0.1";  // 로컬호스트 (루프백 주소)
constexpr int  BUFFER_SIZE = 1024;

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


    // 3. connect()
    //    3-way handshake를 통해 서버와 TCP 연결을=
    //      Client → Server : SYN
    //      Server → Client : SYN-ACK
    //      Client → Server : ACK
    //    연결이 완료되기 전까지 이 호출에서 블로킹
    //    연결 성공 후 send()/recv()로 데이터를 교환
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

    // 4. 입력 -> send() -> recv() 루프
    //    표준 입력(stdin)에서 한 줄을 읽어 서버로 전송하고
    //    서버의 에코 응답을 수신해 출력
    //
    //    send()는 데이터를 송신 버퍼에 넣고 반환
    //    실제 전송은 OS TCP 스택이 담당
    char        buf[BUFFER_SIZE]{};
    std::string line;

    while (true)
    {
        std::cout << "> ";
        if (!std::getline(std::cin, line))
            break;  // EOF (Ctrl+Z)

        if (line == "quit")
            break;

        if (line.empty())
            continue;

        // 개행 문자를 포함해 전송 (서버 출력 형식 맞춤)
        line += "\n";
        send(sock, line.c_str(), static_cast<int>(line.size()), 0);

        // 서버 에코 응답 수신
        int recvLen = recv(sock, buf, BUFFER_SIZE - 1, 0);
        if (recvLen <= 0)
        {
            std::cout << "[CLIENT] Server closed connection.\n";
            break;
        }
        buf[recvLen] = '\0';
        std::cout << "[ECHO] " << buf;
    }

    // 5. 정리
    closesocket(sock);
    WSACleanup();
    std::cout << "[CLIENT] Disconnected.\n";
    return 0;
}
