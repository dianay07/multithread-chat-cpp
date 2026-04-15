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

## Step 2 실행 화면

**서버 — 다중 클라이언트 동시 접속 및 메시지 수신**

![[Step2] Server Test](%5BStep2%5D%20Server%20Test.png)

- 두 클라이언트가 순서대로 접속 → 각각 `Thread started for 127.0.0.1` 로그 출력
- 클라이언트 1과 2가 번갈아 메시지를 전송해도 서버가 동시에 처리 (`[RECV from 127.0.0.1]`)

**클라이언트 — 두 클라이언트 연속 메시지 전송**

![[Step2] Two Client Test](%5BStep2%5D%20Two%20Client%20Test.png)

- 상단: Client 1 콘솔 — `Client 1 Test 1`, `Client 1 Test 3` 연속 전송
- 하단: Client 2 콘솔 — `Client 2 Test 2`, `Client 2 Test 4` 연속 전송
- `quit` 입력 전까지 메시지 전송 가능 (recv 별도 스레드 분리)

---

## Step 4 실행 화면

**서버 + 클라이언트 3개 — JOIN / CHAT / LEAVE / ERROR 전체 시나리오**

![[Step4]](%5BStep4%5D.png)

- 좌상 (서버): 두 클라이언트 접속 확인, `'AD Carry' joined`, `'Support' joined`, `'AD Carry' disconnected` 로그
- 우상 (AD Carry): 접속 후 `[MSG] Support has joined.` 수신, 메시지 송수신, `[LEAVE] Support has left.` 수신
- 좌하 (Support): 접속 후 채팅 송수신, quit 후 정상 종료
- 우하 (Client 3): 이미 접속 중인 `AD Carry` 와 동일 닉네임 입력 → `[ERROR] Nickname 'AD Carry' is already in use.` 출력 후 자동 종료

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

### 클라이언트에서 메시지를 한 번만 보낼 수 있는 문제

**증상**: 첫 번째 메시지 전송 후 다음 입력을 받지 못하고 프로그램이 멈추는 것처럼 보임.

**원인**: `send()` 직후 `recv()`를 같은 루프에서 호출하면 서버의 에코 응답이 올 때까지 블로킹된다. 이 때문에 두 번째 입력 대기로 돌아가지 못함.

```cpp
// 문제 코드 — send 후 recv가 블로킹되어 루프가 멈춤
send(sock, ...);
recv(sock, ...);  // 에코 올 때까지 여기서 블로킹
// → 이 줄에 도달하지 못함
std::getline(std::cin, line);
```

**해결**: `recv()`를 `recvLoop()` 함수로 분리해 별도 스레드에서 실행. 메인 스레드는 `send()`만 담당하므로 블로킹 없이 즉시 다음 입력 대기로 복귀.

```cpp
// client.cpp
std::thread t(recvLoop, sock);
t.detach();

while (gRunning) {
    std::getline(std::cin, line);
    send(sock, ...);  // recv 대기 없이 바로 다음 입력으로
}
```

---

## 프로젝트 구조

```
multithread-chat-cpp/
├── multithread-chat-cpp.sln
├── README.md
├── Common/
│   └── packet.h
├── Server/
│   ├── Server.vcxproj
│   └── server.cpp
└── Client/
    ├── Client.vcxproj
    └── client.cpp
```
