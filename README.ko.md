*이 프로젝트는 42 커리큘럼의 일환으로 myseo, jinwoki2, kkeum이 제작했습니다.*

> English version: [README.md](README.md)

# ft_irc

## 설명 (Description)

**ft_irc**는 엄격한 **C++98** (`-Wall -Wextra -Werror -std=c++98`)로 작성된 논블로킹 단일 스레드 **Internet Relay Chat (IRC) 서버**입니다. RFC 2812를 준수하며 레퍼런스 IRC 클라이언트인 **Irssi**로 동작을 검증했습니다.

### 주요 특징
- **단일 `poll()` 기반 논블로킹 I/O**: `fcntl(fd, F_SETFL, O_NONBLOCK)`과 `poll()` 이벤트 루프를 사용하여, `fork`나 블로킹 없이 다수의 TCP 클라이언트를 동시에 처리합니다. `poll()` 준비 이벤트 1회당 I/O 작업도 1회만 수행합니다.
- **깔끔한 아키텍처 & OS 격리**:
  - **Part A (네트워크 / OS 계층)**: `Server`, `Connection`, `SystemClock`이 TCP 소켓, `poll()` 멀티플렉싱, 라인 프레이밍(`\r\n` 및 `\n` 지원, partial `recv`/`send`, 과대 라인 보호), Flush-then-Close (`QUIT`), `sigaction` 기반 정상 종료(`SIGINT`/`SIGTERM`/`SIGQUIT`)를 담당합니다.
  - **Part B (프로토콜 / 도메인 계층)**: `IrcProtocol`, `MessageParser`, `ClientRegistry`, `ChannelRegistry`, `ReplyBuilder`, `CommandDispatcher`, 16개 IRC 명령어 클래스, 5개 `IModeHandler` 전략 클래스로 구성되며, `ISender`, `IClock`, `IProtocol` 순수 인터페이스 뒤로 격리되어 OS 헤더나 `std::time()`에 전혀 의존하지 않습니다.
  - **합성 루트 (Composition Root)**: `IrcServer`가 `SystemClock`, `IrcProtocol`, `Server`를 합성하여 조립합니다.
- **지원 명령어 (16종)**:
  - 세션 및 등록: `PASS`, `NICK`, `USER`, `CAP` (`LS`/`LIST`/`REQ`/`END`), `PING`, `PONG`, `QUIT`
  - 채널 제어: `JOIN` (다중 채널, 위치 기반 키 매핑, `JOIN 0`), `PART`, `NAMES`
  - 메시징: `PRIVMSG`, `NOTICE` (RFC 2812 §3.3.2에 따른 모든 오류 응답 억제)
  - 관리자 및 모드 제어: `TOPIC`, `INVITE`, `KICK`, `MODE` (`+i`, `+t`, `+k`, `+o`, `+l`, Irssi 호환 `MODE #chan b` → `368`, 유저 `MODE <nick> +i/-i` → `221`)

---

## 사용 방법 (Instructions)

### 빌드 (Compilation)
```bash
make        # ./ircserv 빌드
make re     # 전체 재빌드
make clean  # 오브젝트 및 의존성 파일 제거
make fclean # 오브젝트, 의존성 파일 및 ./ircserv 제거
```

### 서버 실행
```bash
./ircserv <port> <password>
# 예시:
./ircserv 6667 secret
```
`Ctrl+C` (`SIGINT`), `Ctrl+\` (`SIGQUIT`), 또는 `SIGTERM`을 보내면 모든 힙 메모리와 파일 디스크립터를 정리한 뒤 안전하게 종료합니다.

### 레퍼런스 클라이언트(Irssi) 접속
```bash
irssi -c 127.0.0.1 -p 6667 -w secret -n alice
```
Irssi 내부 명령어 예시:
```irc
/join #42Gyeongsan
/topic Welcome to 42Gyeongsan
/mode #42Gyeongsan +itkl key123 5
/invite bob #42Gyeongsan
/kick #42Gyeongsan bob reason
/quit bye
```

### `nc` 접속 (분할 전송 테스트)
```bash
nc -C 127.0.0.1 6667
PA<Ctrl+D>SS secret
NI<Ctrl+D>CK alice
US<Ctrl+D>ER alice 0 * :Alice
JOIN #42Gyeongsan
```

### 자동화 테스트 및 Valgrind 실행
```bash
# CppUTest 단위 및 도메인 E2E 테스트 (CPPUTEST_HOME 필요)
make -C test run

# Python TCP 네트워크 통합 및 부하 테스트 (표준 라이브러리만 사용)
make -C test integration
# 또는 직접 실행:
python3 test/integration_test.py

# 메모리 및 파일 디스크립터 누수 검증
valgrind --leak-check=full --show-leak-kinds=all --track-fds=yes ./ircserv 6667 secret
```

---

## 참고 자료 (Resources)

### 레퍼런스
#### 웹사이트
- [RFC 2812 — Internet Relay Chat: Client Protocol](https://datatracker.ietf.org/doc/html/rfc2812)
- [RFC 1459 — Internet Relay Chat Protocol](https://datatracker.ietf.org/doc/html/rfc1459)
- [Modern IRC Client Protocol Specification](https://modern.ircdocs.horse/)
- [Irssi 공식 문서](https://irssi.org/documentation/)
- [CppUTest 단위 테스트 프레임워크](https://cpputest.github.io/)
- [소켓 통신과 IRC](https://velog.io/@tamagoyakii/42%EC%84%9C%EC%9A%B8-%EC%86%8C%EC%BC%93-%ED%86%B5%EC%8B%A0%EA%B3%BC-IRC)
- [ft_irc 참고 글](https://velog.io/@zinnnn/5.ftirc)

#### 도서
- James W. Grenning, *Test-Driven Development for Embedded C* (임베디드 C를 위한 TDD — ZOMBIES 테스트 리스트, Humble Object, Test Double 격리 패턴)
- 윤성우 저, *윤성우의 열혈 C++ 프로그래밍* (2010, 오렌지미디어)
- 윤성우 저, *윤성우의 열혈 TCP/IP 소켓 프로그래밍* (2010, 오렌지미디어)
- 루 샤오펑 저, *컴퓨터 밑바닥의 비밀* (2024, 김진호 역, 길벗)

### AI 활용 내역 (Use of AI)
프로젝트 전반에서 페어 프로그래밍 및 코드 리뷰 보조 도구로 AI 코딩 어시스턴트를 활용했습니다:
- **설계 및 RFC 검증**: RFC 2812 ABNF 문법, 숫자 응답(Numeric) 엣지 케이스, Irssi 호환 세부 사항(`CAP`, `341`, `368`, 유저 `+i`) 교차 검증.
- **TDD 및 테스트 스위트 작성**: ZOMBIES 테스트 리스트 초안, CppUTest 단위/OOM 테스트(`test/*Test.cpp`), Python TCP 네트워크 통합 테스트(`test/integration_test.py`) 작성 지원.
- **구현 및 코드 리뷰**: Part B 도메인/명령어 모듈(`src/Channel*.cpp`, `src/MessagingCommands.cpp`, `src/OperatorCommands.cpp`, `src/Mode*.cpp`, `src/IrcProtocol.cpp`) 공동 구현, Part A/B 통합 경계(`src/Server.cpp`, `src/Connection.cpp`, `src/IrcServer.cpp`) 검토 및 문서 정리.

모든 설계 결정, 코드 변경, 수동 Irssi/nc QA 세션, Valgrind 검증 및 최종 리뷰는 팀이 직접 수행하고 검증했습니다.

---

## 설계 노트 (Design Notes)

### `<cctype>` 대신 자체 7-bit ASCII 헬퍼를 사용한 이유
- **미정의 동작(Undefined Behavior) 방지**: signed `char` 환경에서 비-ASCII 바이트(`>= 0x80`, 음수 값)를 `<cctype>` 함수(`std::isalpha`, `std::isdigit`, `std::toupper`, `std::tolower`)에 그대로 전달하면 미정의 동작(UB)이 발생합니다.
- **로케일 독립성 및 RFC 2812 준수**: `<cctype>`는 현재 C 로케일에 의존하지만, RFC 2812 IRC 문법은 `letter` (`%x41-5A / %x61-7A`)와 `digit` (`%x30-39`)를 엄격히 7-bit ASCII로 정의합니다.

### 코드 주석의 RFC 2812 ABNF 문법 읽는 법

`src/` 및 `test/`의 명령어 docblock은 평가자가 RFC 명세와 구현 동작을 한 줄씩 대조할 수 있도록 RFC 2812의 파라미터 문법을 **ABNF(Augmented Backus-Naur Form)** 표기로 직접 인용합니다.

#### 1. ABNF 표기법 요약

| 표기 | 의미 | 예시 |
| :--- | :--- | :--- |
| `<name>` | 비단말 규칙 / 파라미터 자리표시자 | `<channel>`, `<key>`, `<nickname>` |
| `( ... )` | 그룹화 (연산자 우선순위 지정) | `( "#" / "&" )` |
| `[ ... ]` | 선택적 요소 (`0` 또는 `1`회; `0*1(...)`의 축약형) | `[ <Part Message> ]` |
| `*( ... )` | `0`회 이상 반복 | `*( "," <channel> )` |
| `1*( ... )` | `1`회 이상 반복 | `1*( "," <key> )` |
| `m*n( ... )` | 범위 반복 (`m`회 이상 `n`회 이하) | `*8( ... )` (`0`–`8`), `1*23( ... )` (`1`–`23`) |
| `a / b` | 선택 (`a` 또는 `b`) | `( <channel> ... ) / "0"` |
| `"..."` | 리터럴 문자열 (ABNF에서는 대소문자 구분 없음) | `","`, `"0"`, `"#"` |
| `%xHH` / `%xHH-HH` | 정확한 ASCII 16진 바이트 또는 범위 | `%x00` (`NUL`), `%x41-5A` (`A`–`Z`) |

#### 2. 핵심 IRC 프레이밍 및 파싱 규칙 (RFC 2812 §2.3.1)

- **공백(`%x20`)은 파라미터 구분자이지 목록 구분자가 아님**: 다중 타깃 인자는 공백 없이 `,`로 구분합니다(`#a,#b`). 두 단어 사이에 공백을 넣으면 다음 파라미터로 분리됩니다.
- **앞에 `:`이 붙으면 `<trailing>` 파라미터 시작**: 항상 마지막 파라미터이며 공백을 포함할 수 있습니다(예: `:going home for dinner`).
- **대소문자 구분 없음 (RFC 2812 §2.2)**: 명령어, 닉네임, 채널명은 스칸디나비아 매핑(`[]\~` ↔ `{}|^`)을 포함해 대소문자를 구분하지 않고 일치시킵니다. 예: `#42Gyeongsan` == `#42gyeongsan`, `Alice[1]` == `alice{1}`.
- **식별자 길이 및 문자 제한 (RFC 2812 §2.3.1)**:
  - **닉네임**: `( letter / special ) *8( letter / digit / special / "-" )` — 1~9자; 숫자나 `-`로 시작 불가 (유효: `alice`, `[bot]_1`; 무효: `0alice`, `-alice`, `tenletters`).
  - **채널명**: `( "#" / "&" ) 1*49( chanstring )` — 2~50자; `#` 또는 `&`로 시작 필수; `NUL`, `BELL` (`0x07`), `CR`, `LF`, 공백, `,`, `:` 금지.
  - **키 (`+k`)**: 1~23자의 7-bit ASCII; `NUL`, `TAB` (`0x09`), `LF`, `VT` (`0x0B`), `FF` (`0x0C`), `CR`, 공백 금지.

#### 3. 명령어 ABNF 및 평가자 테스트 예시

아래 예시는 `PASS`, `NICK`, `USER`로 인증을 마친 뒤 `nc -C <host> <port>`(또는 IRC 클라이언트)로 직접 전송해 확인할 수 있습니다.

##### 등록 및 세션 (`PASS`, `NICK`, `USER`, `PING`, `QUIT`)
- **`PASS <password>`** — `PASS secret`
- **`NICK <nickname>`** — `NICK alice` (중복 시 `433`, 형식 오류 시 `432`)
- **`USER <user> <mode> <unused> <realname>`** — `USER alice 0 * :Alice Kim`
- **`PING <server1>`** — `PING 12345` → `:irc.ft.42 PONG irc.ft.42 :12345`
- **`QUIT [ <Quit Message> ]`** — `QUIT` (기본값 `Client Quit`) 또는 `QUIT :bye all`

**`nickname` vs `username` vs `realname` (`<nickname>!<username>@<host>`):**
| 필드 | 고유성 | 등록 후 변경 가능 여부 | 용도 |
| :--- | :--- | :--- | :--- |
| **`nickname`** | **고유** (대소문자 무관, 중복 시 `433`) | **가능** (`NICK <newnick>`, 채널 피어에게 브로드캐스트) | `PRIVMSG`, `KICK`, `INVITE`, `MODE +o`, `NAMES`의 주 식별 키 |
| **`username`** | 중복 허용 | **불가** (`USER` 재전송 시 `462 ERR_ALREADYREGISTRED`) | `nick!user@host` prefix의 계정/로그인 식별자 |
| **`realname`** | 중복 허용 | **불가** (`USER` 재전송 시 `462 ERR_ALREADYREGISTRED`) | 자유 형식 표시 이름 (trailing `:`로 공백 포함 가능) |

##### `JOIN` (RFC 2812 §3.2.1)
```abnf
Parameters: ( <channel> *( "," <channel> ) [ <key> *( "," <key> ) ] ) / "0"
```
- **단일 채널** (채널 생성 시 생성자에게 `+o` 부여):
  `JOIN #42Gyeongsan` → `JOIN` 에코 후 `353` (`@alice`), `366` 전송 (`332`는 토픽이 있을 때만 전송)
- **다중 채널 동시 입장**:
  `JOIN #a,#b,#c` → `#a`, `#b`, `#c` 순서대로 입장
- **위치 기반 키 매핑 (빈 키 자리 유지)**:
  `JOIN #a,#b,#c k1,,k3` → `#a`→`k1`, `#b`→`""` (키 없음), `#c`→`k3`
- **부분 실패 시 나머지 채널 계속 처리**:
  `JOIN #ok,#locked,#ok2 ,wrong,` → `#ok`, `#ok2` 입장, `#locked`만 `475` 반환
- **가입한 모든 채널 일괄 퇴장**:
  `JOIN 0` → 가입된 모든 채널에 `PART` 브로드캐스트 및 빈 채널 삭제
- **주요 에러 확인**: `JOIN` (`461`), `JOIN nohash` / `JOIN #` (`403`), `+i` (`473`), `+k` (`475`), `+l` (`471`)

##### `PART` (RFC 2812 §3.2.2)
```abnf
Parameters: <channel> *( "," <channel> ) [ <Part Message> ]
```
- **단일 채널, 사유 없음**:
  `PART #42Gyeongsan` → `:alice!alice@localhost PART #42Gyeongsan`
- **다중 채널 + 퇴장 사유**:
  `PART #a,#b :going home` → 두 채널 모두 `:going home` 포함 `PART` 브로드캐스트, 빈 채널 삭제
- **공백 구분자 함정 (중요 RFC 규칙)**:
  `PART #a #b` → `#a`**만** 퇴장하며 `<Part Message>`가 `"#b"`로 설정됨 (`#b`를 두 번째 채널로 파싱하지 않음)
- **주요 에러 확인**: `PART` (`461`), `PART #ghost` (`403`), `PART #notjoined` (`442`)

##### `NAMES` (RFC 2812 §3.2.5)
```abnf
Parameters: [ <channel> *( "," <channel> ) [ <target> ] ]
```
- **파라미터 없음** (서버 전체 채널 조회):
  `NAMES` → 채널마다 `353` 전송(`=` 공개 채널 기호, op는 `@` 접두사) 후 마지막에 `366 <nick> * :End of /NAMES list` 1회 전송
- **특정 채널 지정 (없는 채널 포함)**:
  `NAMES #42Gyeongsan,#ghost` → `#42Gyeongsan`은 `353` + `366`, `#ghost`는 RFC 규정에 따라 `403` 없이 **`366`만** 전송
- **선택적 `<target>` 서버 파라미터**:
  `NAMES #42Gyeongsan server2` → 단일 서버 환경에서는 `<target>`을 무시하고 `#42Gyeongsan`을 정상 조회

##### 메시징 및 관리자 명령어 (RFC 2812 §3.2–§3.3)
- **`PRIVMSG <msgtarget> <text to be sent>`** — `PRIVMSG #42Gyeongsan :hello everyone`, `PRIVMSG bob,charlie :hi`
- **`NOTICE <msgtarget> <text>`** — `NOTICE #42Gyeongsan :automated notice` (`PRIVMSG`와 라우팅은 동일하나 RFC 2812 §3.3.2에 따라 모든 자동 에러 응답 억제)
- **`TOPIC <channel> [ <topic> ]`** — `TOPIC #42Gyeongsan` (조회: `331`/`332`), `TOPIC #42Gyeongsan :New topic` (설정), `TOPIC #42Gyeongsan :` (초기화)
- **`INVITE <nickname> <channel>`** — `INVITE bob #vip` (`341 RPL_INVITING` + `bob`에게 `INVITE` 알림)
- **`KICK <channel> *( "," <channel> ) <user> *( "," <user> ) [<comment>]`** — `KICK #42Gyeongsan bob :rule violation`
- **`MODE <channel> *( ( "-" / "+" ) *<modes> *<modeparams> )`** — `MODE #42Gyeongsan` (조회 `324`), `MODE #42Gyeongsan +itkl s3cr3t 10`, `MODE #42Gyeongsan +o bob`, `MODE #42Gyeongsan -kl s3cr3t`
