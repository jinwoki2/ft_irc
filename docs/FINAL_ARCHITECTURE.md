# ft_irc 최종 아키텍처 & 다이어그램 (완성본 기준)

> 처음 코드를 보는 팀원·평가자도 전체 구조와 데이터 흐름을 5분 안에 파악할 수 있도록, **최종 구현된 코드(`include/`, `src/`) 그대로**를 반영한 Mermaid 다이어그램 문서입니다.
> 초기 계획서([ARCHITECTURE_AND_SPRINT.md](file:///home/jinwoki2/Desktop/github/circle_5/ft_irc/docs/ARCHITECTURE_AND_SPRINT.md))에서 구현 중 발전·확정된 변경 사항은 맨 아래 표에 정리되어 있습니다.

---

## 1. 한눈에 보는 계층 구조 (System Overview)

`IrcServer`가 **Part A(OS/네트워크)**, **Part B(IRC 프로토콜/도메인)**, **`SystemClock`** 을 합성(Composition)합니다. Part B는 순수 인터페이스(`IProtocol`, `ISender`, `IClock`) 뒤로 완전히 격리되어 OS 소켓 없이 CppUTest로 100% 단위·E2E 테스트됩니다.

```mermaid
flowchart LR
    Client["IRC Client (Irssi / nc)"]

    subgraph Entry["Composition Root"]
        Main["main.cpp"]
        IrcSrv["IrcServer"]
    end

    subgraph PartA["Part A: OS / Network Layer"]
        Srv["Server (single poll, non-blocking)"]
        Conn["Connection (recv/send buf + extractLine)"]
        SysClk["SystemClock (std::time)"]
    end

    subgraph Boundary["Pure Interfaces (Boundary)"]
        IProto["IProtocol"]
        ISend["ISender"]
        IClk["IClock"]
    end

    subgraph PartB["Part B: Protocol / Domain Layer (Zero OS Headers)"]
        Proto["IrcProtocol (Facade)"]
        Parser["MessageParser / Message"]
        Disp["CommandDispatcher + 16 ACommands"]
        Mode["ModeCommand + 5 IModeHandlers"]
        Reg["ClientRegistry / ChannelRegistry"]
        Reply["ReplyBuilder / IrcCaseMapping"]
    end

    subgraph Tests["TDD Test Doubles (CppUTest)"]
        Spy["SpySender"]
        Stub["StubClock"]
    end

    Client <-->|"TCP (CRLF / LF)"| Srv
    Main --> IrcSrv
    IrcSrv --> Srv
    IrcSrv --> Proto
    IrcSrv --> SysClk
    Srv --> Conn
    Srv -->|"onConnect / onMessage / onDisconnect"| IProto
    IProto -.->|"implements"| Proto
    Proto -->|"send / close"| ISend
    Proto -->|"now / nowFormatted"| IClk
    ISend -.->|"prod"| Srv
    ISend -.->|"test"| Spy
    IClk -.->|"prod"| SysClk
    IClk -.->|"test"| Stub
    Proto --> Parser
    Proto --> Disp
    Disp --> Mode
    Disp --> Reg
    Disp --> Reply
```

---

## 2. 클래스 다이어그램 1 — 최상위 조립 · Part A · Part B 코어/도메인

```mermaid
classDiagram
    direction TB

    class IrcServer {
        -SystemClock _clock
        -IrcProtocol _protocol
        -Server _server
        +IrcServer(port: int, password: string)
        +~IrcServer()
        +run() void
    }

    class ISender {
        <<interface>>
        +send(fd: int, data: string) void
        +close(fd: int) void
    }

    class IClock {
        <<interface>>
        +now() time_t
        +nowFormatted() string
    }

    class IProtocol {
        <<interface>>
        +setSender(sender: ISender*) void
        +onConnect(fd: int, host: string) void
        +onMessage(fd: int, line: string) void
        +onDisconnect(fd: int) void
    }

    class SystemClock {
        +now() time_t
        +nowFormatted() string
    }

    class Server {
        -int _port
        -int _listenFd
        -IProtocol& _protocol
        -std::vector~pollfd~ _pollFds
        -std::map~int, Connection~ _connections
        +Server(port: int, protocol: IProtocol&)
        +~Server()
        +run() void
        +send(fd: int, data: string) void
        +close(fd: int) void
        -acceptConnection() void
        -handleRead(fd: int) bool
        -handleWrite(fd: int) bool
        -disconnectClient(fd: int) void
    }

    class Connection {
        -int _fd
        -string _host
        -string _recvBuffer
        -string _sendBuffer
        -bool _closingAfterFlush
        -bool _discardingLine
        +Connection(fd: int, host: string)
        +getFd() int
        +getHost() string
        +getRecvBuffer() string&
        +getSendBuffer() string&
        +markClosingAfterFlush() void
        +isClosingAfterFlush() bool
        +setDiscardingLine(discarding: bool) void
        +isDiscardingLine() bool
        +extractLine(outLine: string&) bool
    }

    class IrcProtocol {
        -string _serverName
        -string _password
        -string _createdAt
        -ISender* _sender
        -IClock& _clock
        -MessageParser _parser
        -ReplyBuilder _replyBuilder
        -ClientRegistry _clients
        -ChannelRegistry _channels
        -CommandDispatcher _dispatcher
        +IrcProtocol(password: string, clock: IClock&, serverName: string)
        +setSender(sender: ISender*) void
        +onConnect(fd: int, host: string) void
        +onMessage(fd: int, line: string) void
        +onDisconnect(fd: int) void
    }

    class Message {
        -string _prefix
        -string _command
        -std::vector~string~ _params
        +getPrefix() string
        +getCommand() string
        +getParams() std::vector~string~
        +paramCount() size_t
        +getParam(idx: size_t) string
    }

    class MessageParser {
        +parse(line: string, outMsg: Message&) bool
    }

    class IrcCaseMapping {
        <<utility>>
        +normalize(str: string) string
        +equals(a: string, b: string) bool
        +isValidNickname(nick: string) bool
        +isValidChannelName(name: string) bool
        +isValidKey(key: string) bool
    }

    class ReplyBuilder {
        -string _serverName
        +buildNumeric(target: string, code: int, params: vector, trailing: string) string
        +buildWelcome(client: Client&, createdAt: string) vector~string~
        +buildEvent(prefix: string, cmd: string, params: vector, trailing: string) string
        +buildError(reason: string) string
    }

    class Client {
        -int _fd
        -string _host
        -string _nickname
        -string _username
        -string _realname
        -bool _passAccepted
        -bool _hasNick
        -bool _hasUser
        -bool _capNegotiating
        -bool _registered
        -bool _invisible
        +getFd() int
        +getPrefix() string
        +isRegistered() bool
        +isCapNegotiating() bool
        +isInvisible() bool
        +setCapNegotiating(active: bool) void
        +setInvisible(invisible: bool) void
        +acceptPassword() void
        +setNickname(nick: string) void
        +swapNickname(nick: string&) void
        +setUserInfo(user: string, realname: string) void
        +tryCompleteRegistration() bool
    }

    class ClientRegistry {
        -std::map~int, Client*~ _byFd
        -std::map~string, int~ _fdByNormNick
        +create(fd: int, host: string) Client&
        +remove(fd: int) void
        +findByFd(fd: int) Client*
        +findByNick(nick: string) Client*
        +updateNick(client: Client&, newNick: string) void
        +isNickInUse(nick: string) bool
    }

    class Channel {
        -string _name
        -string _topic
        -string _topicSetter
        -time_t _topicSetAt
        -string _key
        -size_t _userLimit
        -bool _inviteOnly
        -bool _topicRestricted
        -std::set~int~ _members
        -std::set~int~ _operators
        -std::set~int~ _invited
        +canJoin(fd: int, key: string, errCode: int&) bool
        +addMember(fd: int, asOp: bool) void
        +removeMember(fd: int) void
        +isMember(fd: int) bool
        +isOperator(fd: int) bool
        +setOperator(fd: int, enabled: bool) void
        +invite(fd: int) void
        +removeInvite(fd: int) void
        +setTopic(topic: string, setter: string, setAt: time_t) void
        +getModeString(showSecrets: bool) string
    }

    class ChannelRegistry {
        -std::map~string, Channel*~ _byNormName
        +find(name: string) Channel*
        +getOrCreate(name: string, creator: Client&, created: bool&) Channel&
        +removeIfEmpty(name: string) void
        +getAllChannels() vector~Channel*~
        +getChannelsOf(fd: int) vector~Channel*~
        +removeClientFromAll(fd: int) vector~string~
    }

    IrcServer *-- SystemClock
    IrcServer *-- IrcProtocol
    IrcServer *-- Server

    ISender <|.. Server
    IClock <|.. SystemClock
    IProtocol <|.. IrcProtocol

    Server *-- Connection : owns by fd
    Server --> IProtocol : notifies
    IrcProtocol --> ISender : sends via
    IrcProtocol --> IClock : uses

    IrcProtocol *-- MessageParser
    IrcProtocol *-- ReplyBuilder
    IrcProtocol *-- ClientRegistry
    IrcProtocol *-- ChannelRegistry

    MessageParser ..> Message : fills
    ClientRegistry *-- Client : owns
    ChannelRegistry *-- Channel : owns
    Channel o-- Client : tracks by fd
    ClientRegistry ..> IrcCaseMapping : uses
    ChannelRegistry ..> IrcCaseMapping : uses
```

---

## 3. 클래스 다이어그램 2 — Command 디스패치 & MODE 전략 패턴

```mermaid
classDiagram
    direction TB

    class CommandContext {
        +ClientRegistry& clients
        +ChannelRegistry* channels
        +ReplyBuilder& replyBuilder
        +ISender& sender
        +IClock& clock
        +string serverName
        +string password
        +string createdAt
        +sendNumeric(client: Client&, code: int, params: vector, trailing: string) void
        +sendNumeric(client: Client&, code: int, trailing: string) void
        +tryWelcome(client: Client&) void
        +broadcastChannel(chan: Channel&, raw: string, excludeFd: int) void
        +broadcastPeers(client: Client&, raw: string, includeSelf: bool) void
    }

    class CommandDispatcher {
        -std::map~string, ACommand*~ _commands
        +registerCommand(name: string, cmd: ACommand*) void
        +dispatch(ctx: CommandContext&, client: Client&, msg: Message&) void
    }

    class ACommand {
        <<abstract>>
        +requiresRegistration() bool
        +minParams() size_t
        +execute(ctx: CommandContext&, client: Client&, msg: Message&)* void
    }

    class ConnectionCommands {
        <<7 commands>>
        PassCommand
        NickCommand
        UserCommand
        CapCommand
        PingCommand
        PongCommand
        QuitCommand
    }

    class ChannelCommands {
        <<3 commands>>
        JoinCommand
        PartCommand
        NamesCommand
    }

    class MessagingCommands {
        <<2 commands>>
        PrivmsgCommand
        NoticeCommand
    }

    class OperatorCommands {
        <<3 commands>>
        TopicCommand
        InviteCommand
        KickCommand
    }

    class ModeCommand {
        -std::map~char, IModeHandler*~ _handlers
        +ModeCommand()
        +~ModeCommand()
        +execute(ctx, client, msg) void
        -executeUserMode(ctx, client, msg) void
        -executeChannelMode(ctx, client, msg) void
        -applyChannelModeChanges(ctx, chan, client, msg) void
    }

    class IModeHandler {
        <<interface>>
        +needsParam(adding: bool) bool
        +acceptsOptionalParam(adding: bool) bool
        +apply(ctx, chan, actor, adding, param, outApplied) bool
    }

    class InviteModeHandler {
        <<flag i>>
    }
    class TopicModeHandler {
        <<flag t>>
    }
    class KeyModeHandler {
        <<flag k / optional -k>>
    }
    class OperatorModeHandler {
        <<flag o>>
    }
    class LimitModeHandler {
        <<flag l>>
    }

    CommandDispatcher *-- ACommand : owns 16 commands
    CommandDispatcher ..> CommandContext : passes

    ACommand <|-- ConnectionCommands
    ACommand <|-- ChannelCommands
    ACommand <|-- MessagingCommands
    ACommand <|-- OperatorCommands
    ACommand <|-- ModeCommand

    ModeCommand *-- IModeHandler : owns 5 handlers
    IModeHandler <|.. InviteModeHandler
    IModeHandler <|.. TopicModeHandler
    IModeHandler <|.. KeyModeHandler
    IModeHandler <|.. OperatorModeHandler
    IModeHandler <|.. LimitModeHandler
```

---

## 4. 시퀀스 다이어그램 1 — 접속 · Irssi 자동 협상 · 채널 채팅 흐름

실제 Irssi 클라이언트가 접속해 `#42Gyeongsan`에서 대화할 때, **1-`poll`-1-I/O** 규칙에 따라 요청이 흘러가는 전체 과정입니다.

```mermaid
sequenceDiagram
    autonumber
    participant Alice as Alice (Irssi, fd 4)
    participant Srv as Server (Part A)
    participant Conn as Connection (fd 4)
    participant Proto as IrcProtocol (Part B)
    participant Disp as CommandDispatcher
    participant Bob as Bob (Irssi, fd 5)

    Note over Srv: poll() 단일 루프 대기 (listenFd POLLIN)
    Alice->>Srv: TCP connect()
    Srv->>Srv: accept() + fcntl(F_SETFL, O_NONBLOCK)
    Srv->>Conn: Connection(4, "127.0.0.1") 생성
    Srv->>Proto: onConnect(4, "127.0.0.1")

    Note over Alice,Srv: 등록 시퀀스 (CAP LS -> PASS -> NICK -> USER -> CAP END)
    Alice->>Srv: "CAP LS 302\r\nPASS secret\r\nNICK alice\r\nUSER alice 0 * :Alice\r\n"
    Srv->>Srv: ::recv(4) 1회 (POLLIN)
    Srv->>Conn: _recvBuffer.append() + extractLine() 반복
    Conn-->>Srv: 완성 줄 순차 추출 (CRLF / LF, 510B 검사)
    Srv->>Proto: onMessage(4, line)
    Proto->>Disp: MessageParser -> CommandDispatcher -> Cap/Pass/Nick/User
    Disp->>Srv: send(4, ":irc.ft.42 CAP * LS :\r\n")
    Alice->>Srv: "CAP END\r\n"
    Srv->>Proto: onMessage(4, "CAP END")
    Disp->>Srv: send(4, 001~004 Welcome) + POLLOUT ON
    Srv-->>Alice: poll(POLLOUT) -> ::send(4) 1회

    Note over Alice,Srv: Irssi 자동 유저 모드 & 채널 입장
    Alice->>Srv: "MODE alice +i\r\n"
    Srv->>Proto: onMessage(4, "MODE alice +i")
    Disp->>Srv: send(4, ":alice!... MODE alice :+i\r\n")
    Alice->>Srv: "JOIN #42Gyeongsan\r\n"
    Srv->>Proto: onMessage(4, "JOIN #42Gyeongsan")
    Disp->>Srv: send(4, JOIN + 353 @alice + 366)
    Alice->>Srv: "MODE #42Gyeongsan b\r\n"
    Srv->>Proto: onMessage(4, "MODE #42Gyeongsan b")
    Disp->>Srv: send(4, 368 RPL_ENDOFBANLIST)

    Note over Alice,Bob: 채널 채팅 (발신자 제외 브로드캐스트)
    Alice->>Srv: "PRIVMSG #42Gyeongsan :hello\r\n"
    Srv->>Proto: onMessage(4, "PRIVMSG #42Gyeongsan :hello")
    Disp->>Srv: broadcastChannel(excludeFd=4) -> send(5, ...)
    Srv-->>Bob: poll(POLLOUT) -> ::send(5, ":alice!... PRIVMSG #42Gyeongsan :hello\r\n")
```

---

## 5. 시퀀스 다이어그램 2 — `QUIT` (Flush-then-Close) · 비정상 단절 · OS `fd` 재사용

`QUIT` 직후 잔여 줄 차단, `ERROR` 응답 유실 방지, 그리고 `::close(fd)` 직전 동기 정리로 **OS가 같은 `fd`를 재할당해도 이전 상태가 섞이지 않는** 핵심 수명주기입니다.

```mermaid
sequenceDiagram
    autonumber
    participant Alice as Alice (fd 4)
    participant Srv as Server (Part A)
    participant Conn as Connection (fd 4)
    participant Proto as IrcProtocol (Part B)
    participant Bob as Bob (fd 5)

    rect rgb(235, 245, 255)
        Note over Alice,Bob: Case A: 정상 QUIT (Flush-then-Close + 잔여 줄 차단)
        Alice->>Srv: "QUIT :bye\r\nPRIVMSG #ch :zombie\r\n"
        Srv->>Conn: extractLine() -> "QUIT :bye"
        Srv->>Proto: onMessage(4, "QUIT :bye")
        Proto->>Srv: broadcastPeers(excludeSelf) -> send(5, ":alice!... QUIT :bye\r\n")
        Proto->>Srv: send(4, "ERROR :Closing Link: ... (bye)\r\n")
        Proto->>Srv: close(4)
        Srv->>Conn: markClosingAfterFlush() + POLLIN OFF + POLLOUT ON
        Proto->>Proto: removeClientFromAll(4) + clients.remove(4)
        Note over Srv,Conn: handleRead()가 isClosingAfterFlush() 감지 -> 잔여 "zombie" 즉시 폐기
        Srv-->>Bob: poll(POLLOUT) -> ::send(5, QUIT)
        Srv-->>Alice: poll(POLLOUT) -> ::send(4, ERROR)
        Note over Srv: _sendBuffer 비어 있음 + isClosingAfterFlush() == true
        Srv->>Proto: onDisconnect(4) (이미 제거된 fd -> 안전 무시, 중복 QUIT 없음)
        Srv->>Srv: _pollFds 제거 -> _connections.erase(4) -> ::close(4)
    end

    rect rgb(255, 243, 235)
        Note over Alice,Bob: Case B: 비정상 단절 (TCP RST / EOF) -> OS fd 재사용 안전성
        Alice--xSrv: TCP RST (recv() <= 0 또는 POLLERR/POLLHUP)
        Srv->>Proto: onDisconnect(4) (반드시 ::close(4) 이전에 동기 호출!)
        Proto->>Srv: broadcastPeers -> send(5, ":alice!... QUIT :Connection closed\r\n")
        Proto->>Proto: removeClientFromAll(4) (멤버십 + 미가입 초대권 + 빈 채널 삭제)
        Proto->>Proto: clients.remove(4) (닉네임 해제 + Client 삭제)
        Srv->>Srv: _pollFds 제거 -> _connections.erase(4) -> ::close(4)
        Note over Srv,Proto: 직후 새 유저가 접속해 OS가 fd 4를 재할당해도 이전 인증/닉/채널/초대권 0건
    end
```

---

## 6. 초기 설계(`ARCHITECTURE_AND_SPRINT.md`) 대비 최종 완성본 변경점

| 영역 | 초기 설계안 | 최종 완성본 | 변경 이유 |
| :--- | :--- | :--- | :--- |
| **프레이밍 위치** | A 유지 vs B `StreamFramer` 유보 | **Option A 확정** — `Connection::extractLine()` | Humble Object 패턴으로 `Server::handleRead()` 단순화 + CppUTest 단위 테스트(`ServerPartTest`) 가능 + `nc` `\n`·510B·`_discardingLine` 꼬리 주입 방어 |
| **Part A I/O & 시그널** | `while` `EAGAIN` 루프, `F_GETFL`, `queueMessage`, `while(true)` | **1-`poll`-1-I/O**, `fcntl(fd, F_SETFL, O_NONBLOCK)` 단일 호출, `POLLIN→POLLOUT→POLLHUP` 순서, `sigaction`(`SIGINT`/`SIGTERM`/`SIGQUIT`) | 42 평가지 p.3 0점 컷 규칙 준수 + `QUIT+FIN` `ERROR` 유실 방지 + Valgrind 0-leak 깔끔 종료 |
| **`Client`** | 등록 상태 머신만 보유 | `_invisible` (`+i`/`-i`) + `swapNickname()` 추가 | Irssi 접속 직후 자동 `MODE <nick> +i` 무오류 처리 + `ClientRegistry::updateNick()` OOM strong exception safety |
| **`ChannelRegistry`** | `getChannelsOf`, `removeClientFromAll` | `getAllChannels()` 추가 + `removeClientFromAll()`에서 **미가입 초대권까지 정리** | 인자 없는 `NAMES` 지원 + OS `fd` 재사용 시 이전 초대권 유출 원천 차단 |
| **`IModeHandler`** | `needsParam(bool)` + `apply(...)` | 순수 가상 `acceptsOptionalParam(bool) = 0` 추가 | `MODE #ch -k` (bare `nc`), `MODE #ch -k *` (Irssi), `MODE #ch -k+o key bob` 모두 파라미터 밀림 없이 호환 |
| **`IrcProtocol`** | 기본 `onConnect`/`onMessage`/`onDisconnect` | 빈 `host`→`"localhost"` 폴백, 중복 `fd` 위임 정리, `onMessage`/`onDisconnect` `std::bad_alloc` 격리, `registerOwned<CmdT>` | S3-1 통합 안전성 + C++98 인자 평가 순서 OOM 누수 차단 |
| **임시 스텁** | `IrcCore`, `Common.hpp`, `Command.hpp`, `Commands.cpp` | 전량 제거 | 죽은 코드 제거 및 `ISender`/`IProtocol` 단일 경계 확립 |
