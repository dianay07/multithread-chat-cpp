# multithread-chat-cpp

C++ 멀티스레드 TCP 채팅 서버/클라이언트 — 게임 클라이언트 프로그래머 포트폴리오용

순수 C++17 + Winsock2 사용. 외부 라이브러리 없음.

---

## 빌드 환경

| 항목 | 내용 |
|---|---|
| IDE | Visual Studio 2022 |
| 언어 | C++17 |
| 플랫폼 | Windows x64 |
| 외부 의존성 | ws2_32.lib (Winsock2, Windows 기본 제공) |

---

## 빌드 방법

1. `multithread-chat-cpp.sln` 파일을 Visual Studio 2022로 연다.
2. 솔루션 탐색기에서 **Server** 프로젝트 우클릭 → **빌드**
3. 솔루션 탐색기에서 **Client** 프로젝트 우클릭 → **빌드**
4. 출력 경로: `x64/Debug/Server.exe`, `x64/Debug/Client.exe`

또는 메뉴 **빌드 → 솔루션 빌드 (Ctrl+Shift+B)** 로 한 번에 빌드 가능.

---

## 실행 방법

1. `Server.exe` 실행 (먼저 실행)
2. `Client.exe` 실행 (별도 터미널)
3. Client 콘솔에 메시지 입력 → Enter
4. `quit` 입력 시 Client 종료

---

## 단계별 구현 내용

| Step | 내용 | 핵심 개념 |
|---|---|---|
| Step 1 | socket / bind / listen / accept / send / recv 기본 흐름 | TCP 연결 수립, 블로킹 I/O |
| Step 2 | std::thread로 클라이언트마다 개별 스레드 생성 | 멀티스레딩, 스레드 생명주기 |
| Step 3 | 접속자 목록(vector\<SOCKET\>) + mutex, 전체 브로드캐스트 | 공유 자원, 임계 구역, 동기화 |
| Step 4 | 패킷 구조체 (헤더: 타입+길이 / 바디: 메시지) | 직렬화, 프로토콜 설계 |

---

## Step 1 실행 화면

**서버-클라이언트 연결 및 메시지 송수신**

![Server-Client connect](Server-Client%20connect.png)

- 좌: Server 콘솔 — Winsock 초기화 → 소켓 생성 → bind/listen → 클라이언트 접속 확인 → 메시지 수신(`[RECV]`)
- 우: Client 콘솔 — 서버 연결 완료 후 메시지 입력 및 전송

**서버 종료 후 클라이언트 감지**

![Server disconnected](Server%20disconnected.png)

- 서버가 먼저 종료되면 Client에서 `[CLIENT] Server closed connection.` 을 출력하고 정상 종료

---

## 트러블슈팅

### `'wsaData': 선언되지 않은 식별자입니다` (C2065)

**증상**: `client.cpp` 빌드 시 wsaData undeclared 에러 발생. VS 재시작 후에도 동일.

**원인**: `client.cpp`가 UTF-8 without BOM으로 저장된 상태에서 한국어 Windows의 시스템 코드 페이지(949, EUC-KR)로 MSVC가 파일을 읽으면서 발생. 한국어 주석의 UTF-8 바이트 시퀀스가 EUC-KR로 잘못 해석되어 `WSADATA wsaData;` 선언이 파서에 제대로 인식되지 않음.

빌드 로그에 선행 경고로 확인 가능:
```
warning C4819: 현재 코드 페이지(949)에서 표시할 수 없는 문자가 파일에 들어 있습니다.
```

**해결**: `Client.vcxproj`의 컴파일러 옵션에 `/utf-8` 플래그 추가. MSVC가 시스템 코드 페이지에 관계없이 소스 파일을 UTF-8로 읽도록 강제.

```xml
<AdditionalOptions>/utf-8 %(AdditionalOptions)</AdditionalOptions>
```

---

## 프로젝트 구조

```
multithread-chat-cpp/
├── multithread-chat-cpp.sln
├── README.md
├── Server/
│   ├── Server.vcxproj
│   └── server.cpp
└── Client/
    ├── Client.vcxproj
    └── client.cpp
```
