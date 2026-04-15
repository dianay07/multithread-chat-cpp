#pragma once
// ──────────────────────────────────────────────────────────────────────────
//  Common/packet.h  —  Step 4: 구조화 패킷 프로토콜
//
//  [CS 개념] 직렬화(Serialization)
//    메모리의 구조체를 바이트 스트림으로 변환해 네트워크로 전송 가능하게 만드는 과정.
//    역직렬화(Deserialization)는 반대 방향 변환.
//
//  [게임 네트워크 관행] 2-pass recv 패턴
//    헤더(type + length)를 먼저 수신해 패킷 경계를 파악한 뒤,
//    length 만큼 바디를 추가 수신하는 방식이 표준.
//    이 패턴은 이후 IOCP 포팅 시 WSARecv + OVERLAPPED 로 자연스럽게 이어진다.
// ──────────────────────────────────────────────────────────────────────────

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>   // htons, ntohs
#include <cstdint>      // uint16_t
#include <string>
#include <vector>
#include <cstring>      // memcpy

// ──────────────────────────────────────────────────────────────────────────
//  PacketType  (uint16_t 기반 enum class)
//
//  enum class : 암묵적 int 변환 금지 → 타입 안전성 확보.
//  uint16_t   : 헤더 필드 크기와 동일하게 맞춰 형 변환 비용 제거.
//               최대 65535 타입 — 채팅/룸/전투 메시지가 늘어도 충분.
// ──────────────────────────────────────────────────────────────────────────
enum class PacketType : uint16_t
{
    JOIN  = 1,   // 클라이언트 → 서버 : 닉네임 등록 요청
    LEAVE = 2,   // 서버 → 전체       : 퇴장 알림 (서버가 생성)
    CHAT  = 3,   // 양방향            : 채팅 메시지
    ERR   = 4,   // 서버 → 클라이언트 : 에러 알림 (닉네임 중복 등)
                 // ERROR 는 Windows 헤더에서 0으로 정의된 매크로이므로 ERR 사용
};

// ──────────────────────────────────────────────────────────────────────────
//  PacketHeader  (4 bytes, no padding)
//
//  #pragma pack(push, 1) : 구조체 멤버 사이 패딩을 제거해
//                          sizeof(PacketHeader) == 4 를 보장.
//                          플랫폼/컴파일러 간 레이아웃 불일치 방지.
//
//  전송 전 htons(), 수신 후 ntohs() 로 네트워크 바이트 오더 변환.
//  (리틀 엔디안 Windows ↔ 네트워크 표준인 빅 엔디안 사이 변환)
// ──────────────────────────────────────────────────────────────────────────
#pragma pack(push, 1)
struct PacketHeader
{
    uint16_t type;    // PacketType 값 (network byte order)
    uint16_t length;  // 바디 길이 in bytes (network byte order)
};
#pragma pack(pop)

constexpr int HEADER_SIZE      = sizeof(PacketHeader);  // == 4
constexpr int MAX_NICKNAME_LEN = 32;
constexpr int MAX_BODY_LEN     = 512;

// ──────────────────────────────────────────────────────────────────────────
//  serialize
//  PacketType + body string → 전송 가능한 바이트 벡터 반환.
//
//  반환 타입 std::vector<char> :
//    - 힙 할당으로 크기 제한 없음
//    - IOCP 확장 시 WSASend 에 &buf[0] 포인터를 바로 넘길 수 있음
//    - NRVO(Named Return Value Optimization)로 불필요한 복사 없음
// ──────────────────────────────────────────────────────────────────────────
inline std::vector<char> serialize(PacketType type, const std::string& body)
{
    const uint16_t bodyLen = static_cast<uint16_t>(body.size());

    PacketHeader hdr;
    hdr.type   = htons(static_cast<uint16_t>(type));   // host → network
    hdr.length = htons(bodyLen);

    std::vector<char> buf(HEADER_SIZE + bodyLen);
    std::memcpy(buf.data(), &hdr, HEADER_SIZE);
    std::memcpy(buf.data() + HEADER_SIZE, body.data(), bodyLen);
    return buf;
}

// ──────────────────────────────────────────────────────────────────────────
//  deserializeHeader
//  수신 버퍼의 첫 HEADER_SIZE 바이트에서 PacketHeader 를 추출.
//  호출 전제: buf 에 최소 HEADER_SIZE 바이트가 채워져 있어야 한다.
// ──────────────────────────────────────────────────────────────────────────
inline PacketHeader deserializeHeader(const char* buf)
{
    PacketHeader hdr;
    std::memcpy(&hdr, buf, HEADER_SIZE);
    hdr.type   = ntohs(hdr.type);    // network → host
    hdr.length = ntohs(hdr.length);
    return hdr;
}

// ──────────────────────────────────────────────────────────────────────────
//  recvAll
//  TCP 스트림의 부분 수신(partial recv) 문제를 해결하는 헬퍼.
//
//  [CS 개념] TCP 스트림과 패킷 경계
//    TCP는 바이트 스트림 프로토콜이다. 송신 측이 N 바이트를 send() 해도
//    수신 측 recv() 에서 한 번에 N 바이트가 오는 것이 보장되지 않는다.
//    (MTU 분할, 커널 버퍼 상황에 따라 여러 번에 나눠 도착할 수 있음)
//    따라서 원하는 크기(needed)가 채워질 때까지 반복 recv 해야 한다.
//
//  반환값: needed 바이트를 모두 수신하면 true,
//          연결 끊김(0) 또는 에러(<0) 발생 시 false.
// ──────────────────────────────────────────────────────────────────────────
inline bool recvAll(SOCKET sock, char* buf, int needed)
{
    int received = 0;
    while (received < needed)
    {
        int n = recv(sock, buf + received, needed - received, 0);
        if (n <= 0)
            return false;   // 연결 종료 or 에러
        received += n;
    }
    return true;
}
