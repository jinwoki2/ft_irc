# `CommandContext` 브로드캐스트 설계 (`broadcastChannel` vs `broadcastPeers`)

[CommandContext.hpp](file:///home/jinwoki2/Desktop/github/circle_5/ft_irc/include/CommandContext.hpp) / [CommandContext.cpp](file:///home/jinwoki2/Desktop/github/circle_5/ft_irc/src/CommandContext.cpp)에는 두 종류의 브로드캐스트 헬퍼가 분리되어 있습니다.

```cpp
void broadcastChannel(const Channel& chan, const std::string& raw, int excludeFd = -1) const;
void broadcastPeers(const Client& client, const std::string& raw, bool includeSelf) const;
```

---

## 1. 왜 두 메서드를 분리했는가?

IRC 이벤트는 **전파 기준(Scope)** 이 서로 다른 두 범주로 나뉩니다.

| 구분 | `broadcastChannel` | `broadcastPeers` |
| :--- | :--- | :--- |
| **전파 기준** | **특정 단일 채널 1개** (`Channel`) | **특정 유저가 공유하는 모든 채널의 피어 합집합** (`Client`) |
| **대상 산출** | `chan.getMembers()` 직접 순회 | `channels->getChannelsOf(selfFd)`로 모든 채널을 모아 `std::set<int>`으로 **중복 제거** |
| **대표 명령** | `JOIN`, `PART`, `PRIVMSG #ch`, `NOTICE #ch`, `TOPIC`, `KICK`, `MODE` | 등록 후 `NICK` 변경, `QUIT`, `onDisconnect` |

### `broadcastPeers`를 `broadcastChannel` 반복 호출로 대체할 수 없는 이유
1. **중복 수신 방지 (Deduplication)**:
   - Alice와 Bob이 `#a`, `#b` 두 채널에 동시에 가입해 있을 때 Alice가 `NICK` 변경이나 `QUIT`을 수행하면, 각 채널에 `broadcastChannel`을 호출할 경우 Bob이 동일한 `NICK`/`QUIT` 라인을 **2번 중복 수신**하게 됩니다.
   - `broadcastPeers`는 공유 채널들의 멤버 `fd`를 `std::set<int> targets`에 모아 **유저당 정확히 1회만** 전송합니다.
2. **채널 미가입 유저 지원**:
   - Alice가 어떤 채널에도 가입하지 않은 상태에서 `NICK`을 변경해도, 본인 클라이언트 상태 갱신을 위해 `:old!u@h NICK :new` 에코를 받아야 합니다. `broadcastPeers(..., true)`는 소속 채널이 0개여도 본인에게 정상 전송합니다.

---

## 2. 마지막 인자는 각각 언제 사용되는가?

### A. `broadcastChannel(chan, raw, int excludeFd = -1)`
단일 채널 멤버 중 **특정 1명(보통 발신자)을 제외할지 여부**를 결정합니다.

| 인자 값 | 의미 | 사용 명령 | 이유 (RFC 2812) |
| :--- | :--- | :--- | :--- |
| **생략 (`-1`)** | **발신자 포함 채널 전원 전송** (유효 소켓 `fd >= 0`과 일치하지 않으므로 전원 수신) | `JOIN`, `PART`, `JOIN 0`, `TOPIC` 변경, `KICK`, `MODE` 변경 | 채널 상태 변경 이벤트는 명령을 실행한 본인도 서버 확정(echo)을 받아야 클라이언트 UI/멤버 목록이 동기화됨 |
| **`client.getFd()`** | **발신자 1명 제외, 나머지 멤버에게만 전송** | `PRIVMSG #chan`, `NOTICE #chan` | 채팅 메시지는 발신자 클라이언트가 로컬 화면에 이미 출력하므로 서버가 되돌려 보내면 본인 창에 메시지가 2번 표시됨 |

```cpp
// 예 1) JOIN / PART / TOPIC / KICK / MODE — 발신자 포함 전원
ctx.broadcastChannel(chan, raw);

// 예 2) PRIVMSG #42Gyeongsan :hello — 발신자 제외
ctx.broadcastChannel(chan, raw, client.getFd());
```

---

### B. `broadcastPeers(client, raw, bool includeSelf)`
공유 채널 피어들에게 전파할 때 **이벤트 주체(`client`) 본인도 함께 받을지 여부**를 결정합니다.

| 인자 값 | 의미 | 사용 명령 | 이유 (RFC 2812) |
| :--- | :--- | :--- | :--- |
| **`true`** | **본인 + 공유 채널 피어 전원** (각 1회) | 등록 후 `NICK` 변경 | 본인의 닉네임 변경이 서버에서 승인되었음을 클라이언트에 알리기 위해 본인에게도 `:old!u@h NICK :new` 에코 필요 |
| **`false`** | **본인 제외, 공유 채널 피어에게만** (각 1회) | `QUIT`, 비정상 단절(`onDisconnect`) | 정상 `QUIT` 시 본인에게는 `QUIT` 브로드캐스트 대신 `ERROR :Closing Link: ...`를 전송 후 연결을 닫고, 비정상 단절 시에는 본인 소켓이 이미 끊긴 상태이므로 피어에게만 전파 |

```cpp
// 예 1) NICK 변경 — 본인 포함 + 공유 채널 피어 (중복 1회)
ctx.broadcastPeers(client, nickRaw, true);

// 예 2) QUIT / onDisconnect — 본인 제외 + 공유 채널 피어 (중복 1회)
ctx.broadcastPeers(client, quitRaw, false);
```
