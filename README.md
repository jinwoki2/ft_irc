*This project has been created as part of the 42 curriculum by myseo, jinwoki2, kkeum.*

# ft_irc

## Description

**ft_irc** is a non-blocking, single-threaded **Internet Relay Chat (IRC) server** written in strict **C++98** (`-Wall -Wextra -Werror -std=c++98`), compliant with RFC 2812 and verified against **Irssi** as the reference IRC client.

### Key Features
- **Single-`poll()` Non-Blocking I/O**: Handles multiple simultaneous TCP clients without forking or blocking, using `fcntl(fd, F_SETFL, O_NONBLOCK)` and strictly one I/O operation per `poll()` readiness event.
- **Clean Architecture & OS Isolation**:
  - **Part A (Network / OS Layer)**: `Server`, `Connection`, and `SystemClock` manage TCP sockets, `poll()` multiplexing, line framing (`\r\n` and bare `\n`, partial `recv`/`send`, oversized-line protection), Flush-then-Close (`QUIT`), and `sigaction`-based graceful shutdown (`SIGINT`/`SIGTERM`/`SIGQUIT`).
  - **Part B (Protocol / Domain Layer)**: `IrcProtocol`, `MessageParser`, `ClientRegistry`, `ChannelRegistry`, `ReplyBuilder`, `CommandDispatcher`, 16 IRC command classes, and 5 `IModeHandler` strategy classes — completely isolated from OS headers and `std::time()` behind `ISender`, `IClock`, and `IProtocol` pure interfaces.
  - **Composition Root**: `IrcServer` composes `SystemClock`, `IrcProtocol`, and `Server`.
- **Supported Commands (16)**:
  - Session & registration: `PASS`, `NICK`, `USER`, `CAP` (`LS`/`LIST`/`REQ`/`END`), `PING`, `PONG`, `QUIT`
  - Channel operations: `JOIN` (multi-channel, positional keys, `JOIN 0`), `PART`, `NAMES`
  - Messaging: `PRIVMSG`, `NOTICE` (RFC 2812 §3.3.2 strict error suppression)
  - Operator & mode control: `TOPIC`, `INVITE`, `KICK`, `MODE` (`+i`, `+t`, `+k`, `+o`, `+l`, Irssi `MODE #chan b` → `368`, and user `MODE <nick> +i/-i` → `221`)

---

## Instructions

### Compilation
```bash
make        # builds ./ircserv
make re     # clean rebuild
make clean  # removes object and dependency files
make fclean # removes objects, dependencies, and ./ircserv
```

### Running the Server
```bash
./ircserv <port> <password>
# Example:
./ircserv 6667 secret
```
Press `Ctrl+C` (`SIGINT`), `Ctrl+\` (`SIGQUIT`), or send `SIGTERM` to shut down cleanly and release all heap memory and file descriptors.

### Connecting with the Reference Client (Irssi)
```bash
irssi -c 127.0.0.1 -p 6667 -w secret -n alice
```
Inside Irssi:
```irc
/join #42Gyeongsan
/topic Welcome to 42Gyeongsan
/mode #42Gyeongsan +itkl key123 5
/invite bob #42Gyeongsan
/kick #42Gyeongsan bob reason
/quit bye
```

### Connecting with `nc` (Partial Command Test)
```bash
nc -C 127.0.0.1 6667
PA<Ctrl+D>SS secret
NI<Ctrl+D>CK alice
US<Ctrl+D>ER alice 0 * :Alice
JOIN #42Gyeongsan
```

### Running Automated Tests & Valgrind
```bash
# CppUTest unit & domain E2E suite (requires CPPUTEST_HOME)
make -C test run

# Python TCP network integration & load test suite (stdlib only)
make -C test integration
# or directly:
python3 test/integration_test.py

# Memory & file descriptor leak verification
valgrind --leak-check=full --show-leak-kinds=all --track-fds=yes ./ircserv 6667 secret
```

---

## Resources

### References
#### website
- [RFC 2812 — Internet Relay Chat: Client Protocol](https://datatracker.ietf.org/doc/html/rfc2812)
- [RFC 1459 — Internet Relay Chat Protocol](https://datatracker.ietf.org/doc/html/rfc1459)
- [Modern IRC Client Protocol Specification](https://modern.ircdocs.horse/)
- [Irssi Official Documentation](https://irssi.org/documentation/)
- [CppUTest Unit Testing Framework](https://cpputest.github.io/)
- [Socket Communication and IRC](https://velog.io/@tamagoyakii/42%EC%84%9C%EC%9A%B8-%EC%86%8C%EC%BC%93-%ED%86%B5%EC%8B%A0%EA%B3%BC-IRC)
- [ft_irc](https://velog.io/@zinnnn/5.ftirc)

#### book
- James W. Grenning, *Test-Driven Development for Embedded C* (ZOMBIES Test Lists, Humble Object, and Test Double isolation patterns)
- Yoon Sung-woo, *Passionate C++ Programming* (윤성우 저, 윤성우의 열혈 C++, 2010, 오렌지미디어)
- Yoon Sung-woo, *Passionate TCP/IP Socket Programming* (윤성우 저, 윤성우의 열혈 TCP/IP 소켓 프로그래밍, 2010, 오렌지미디어)
- Lu Xiaofeng, *The Secret Behind the Computer* (루 샤오펑 저, 컴퓨터 밑바닥의 비밀, 2024, 김진호 역, 길벗)


### Use of AI
AI coding assistants were used as pair-programming and review aids throughout the project for:
- **Design & RFC Verification**: Cross-checking RFC 2812 ABNF syntax, numeric reply edge cases, and Irssi compatibility details (`CAP`, `341`, `368`, user `+i`).
- **TDD & Test Suite Authoring**: Drafting ZOMBIES test lists, CppUTest unit/OOM tests (`test/*Test.cpp`), and the Python TCP network integration suite (`test/integration_test.py`).
- **Implementation & Code Review**: Co-implementing Part B domain/command modules (`src/Channel*.cpp`, `src/MessagingCommands.cpp`, `src/OperatorCommands.cpp`, `src/Mode*.cpp`, `src/IrcProtocol.cpp`), reviewing Part A/B integration boundaries (`src/Server.cpp`, `src/Connection.cpp`, `src/IrcServer.cpp`), and organizing documentation.

All design decisions, code changes, manual Irssi/nc QA sessions, Valgrind checks, and final reviews were verified and owned by the team.

---

## Design Notes

### Why Custom 7-bit ASCII Helpers Instead of `<cctype>`
- **Undefined Behavior prevention**: Passing a negative `char` value (such as non-ASCII octets `>= 0x80` on platforms with signed `char`) directly to `<cctype>` functions (`std::isalpha`, `std::isdigit`, `std::toupper`, `std::tolower`) causes Undefined Behavior.
- **Locale independence & RFC 2812 compliance**: `<cctype>` depends on the active C locale, whereas RFC 2812 IRC grammar strictly defines `letter` (`%x41-5A / %x61-7A`) and `digit` (`%x30-39`) in 7-bit ASCII.

### Reading RFC 2812 ABNF Syntax in Code Comments

Command docblocks in `src/` and `test/` quote parameter grammar directly from RFC 2812 using **ABNF (Augmented Backus-Naur Form)** so evaluators can cross-check implementation behavior against the RFC line by line.

#### 1. ABNF Notation Quick Reference

| Notation | Meaning | Example |
| :--- | :--- | :--- |
| `<name>` | Non-terminal rule / placeholder parameter | `<channel>`, `<key>`, `<nickname>` |
| `( ... )` | Grouping (controls operator precedence) | `( "#" / "&" )` |
| `[ ... ]` | Optional element (`0` or `1` time; shorthand for `0*1(...)`) | `[ <Part Message> ]` |
| `*( ... )` | `0` or more repetitions | `*( "," <channel> )` |
| `1*( ... )` | `1` or more repetitions | `1*( "," <key> )` |
| `m*n( ... )` | Bounded repetition (`m` to `n` times, inclusive) | `*8( ... )` (`0`–`8`), `1*23( ... )` (`1`–`23`) |
| `a / b` | Alternative (`a` or `b`) | `( <channel> ... ) / "0"` |
| `"..."` | Literal string (case-insensitive in ABNF) | `","`, `"0"`, `"#"` |
| `%xHH` / `%xHH-HH` | Exact ASCII octet or inclusive hex range | `%x00` (`NUL`), `%x41-5A` (`A`–`Z`) |

#### 2. Key IRC Framing & Parsing Rules (RFC 2812 §2.3.1)

- **Space (`%x20`) separates parameters — NOT list items**: Multi-target arguments are separated by `,` with no spaces (`#a,#b`). Putting a space between two words starts the next parameter.
- **Leading `:` starts the `<trailing>` parameter**: It is always the final parameter and may contain spaces (e.g., `:going home for dinner`).
- **Case-insensitivity (RFC 2812 §2.2)**: Commands, nicknames, and channel names match case-insensitively with IRC Scandinavian mapping (`[]\~` ↔ `{}|^`). For example, `#42Gyeongsan` equals `#42gyeongsan`, and `Alice[1]` equals `alice{1}`.
- **Identifier boundaries (RFC 2812 §2.3.1)**:
  - **Nickname**: `( letter / special ) *8( letter / digit / special / "-" )` — 1–9 chars; cannot start with a digit or `-` (valid: `alice`, `[bot]_1`; invalid: `0alice`, `-alice`, `tenletters`).
  - **Channel**: `( "#" / "&" ) 1*49( chanstring )` — 2–50 chars; must start with `#` or `&`; forbids `NUL`, `BELL` (`0x07`), `CR`, `LF`, space, `,`, `:`.
  - **Key (`+k`)**: 1–23 7-bit ASCII chars; forbids `NUL`, `TAB` (`0x09`), `LF`, `VT` (`0x0B`), `FF` (`0x0C`), `CR`, space.

#### 3. Command ABNF & Evaluator Test Examples

All examples below can be sent directly over `nc -C <host> <port>` (or any IRC client) after authenticating with `PASS`, `NICK`, and `USER`.

##### Registration & Session (`PASS`, `NICK`, `USER`, `PING`, `QUIT`)
- **`PASS <password>`** — `PASS secret`
- **`NICK <nickname>`** — `NICK alice` (collisions return `433`, invalid format returns `432`)
- **`USER <user> <mode> <unused> <realname>`** — `USER alice 0 * :Alice Kim`
- **`PING <server1>`** — `PING 12345` → `:irc.ft.42 PONG irc.ft.42 :12345`
- **`QUIT [ <Quit Message> ]`** — `QUIT` (defaults to `Client Quit`) or `QUIT :bye all`

**`nickname` vs `username` vs `realname` (`<nickname>!<username>@<host>`):**
| Field | Uniqueness | Mutable After Registration | Purpose |
| :--- | :--- | :--- | :--- |
| **`nickname`** | **Unique** (case-insensitive, `433` on collision) | **Yes** (`NICK <newnick>`, broadcasts to channel peers) | Primary routing key for `PRIVMSG`, `KICK`, `INVITE`, `MODE +o`, and `NAMES` |
| **`username`** | Duplicates allowed | **No** (`462 ERR_ALREADYREGISTRED` if `USER` resent) | Account/login identifier in the `nick!user@host` prefix |
| **`realname`** | Duplicates allowed | **No** (`462 ERR_ALREADYREGISTRED` if `USER` resent) | Free-form display string (spaces allowed via trailing `:`) |

##### `JOIN` (RFC 2812 §3.2.1)
```abnf
Parameters: ( <channel> *( "," <channel> ) [ <key> *( "," <key> ) ] ) / "0"
```
- **Single channel** (creates channel and grants `+o` to creator):
  `JOIN #42Gyeongsan` → echoes `JOIN`, then `353` (`@alice`) and `366` (`332` is sent only if a topic exists)
- **Multiple channels at once**:
  `JOIN #a,#b,#c` → joins `#a`, `#b`, `#c` in order
- **Positional key alignment (empty slots preserved)**:
  `JOIN #a,#b,#c k1,,k3` → maps `#a`→`k1`, `#b`→`""` (no key), `#c`→`k3`
- **Partial failure continues remaining channels**:
  `JOIN #ok,#locked,#ok2 ,wrong,` → joins `#ok` and `#ok2`, returns `475` for `#locked`
- **Leave all joined channels**:
  `JOIN 0` → broadcasts `PART` to every joined channel and deletes channels that become empty
- **Common error checks**: `JOIN` (`461`), `JOIN nohash` / `JOIN #` (`403`), `+i` (`473`), `+k` (`475`), `+l` (`471`)

##### `PART` (RFC 2812 §3.2.2)
```abnf
Parameters: <channel> *( "," <channel> ) [ <Part Message> ]
```
- **Single channel, no reason**:
  `PART #42Gyeongsan` → `:alice!alice@localhost PART #42Gyeongsan`
- **Multiple channels with trailing reason**:
  `PART #a,#b :going home` → broadcasts `PART` with `:going home` to both channels; empty channels are deleted
- **Space-separator trap (important RFC rule)**:
  `PART #a #b` → leaves **only** `#a` with `<Part Message>` set to `"#b"` (`#b` is NOT parsed as a second channel)
- **Common error checks**: `PART` (`461`), `PART #ghost` (`403`), `PART #notjoined` (`442`)

##### `NAMES` (RFC 2812 §3.2.5)
```abnf
Parameters: [ <channel> *( "," <channel> ) [ <target> ] ]
```
- **No parameters** (lists all channels on the server):
  `NAMES` → one `353` per channel (`=` public symbol, `@` prefix for ops), followed by a single `366 <nick> * :End of /NAMES list`
- **Specific channels (including missing ones)**:
  `NAMES #42Gyeongsan,#ghost` → sends `353` + `366` for `#42Gyeongsan`, and **only `366`** for `#ghost` (no `403` error per RFC)
- **Optional `<target>` server parameter**:
  `NAMES #42Gyeongsan server2` → `<target>` is ignored on a single-server instance and lists `#42Gyeongsan` normally

##### Messaging & Operator Commands (RFC 2812 §3.2–§3.3)
- **`PRIVMSG <msgtarget> <text to be sent>`** — `PRIVMSG #42Gyeongsan :hello everyone`, `PRIVMSG bob,charlie :hi`
- **`NOTICE <msgtarget> <text>`** — `NOTICE #42Gyeongsan :automated notice` (identical routing to `PRIVMSG`, but suppresses all automatic error replies per RFC 2812 §3.3.2)
- **`TOPIC <channel> [ <topic> ]`** — `TOPIC #42Gyeongsan` (query: `331`/`332`), `TOPIC #42Gyeongsan :New topic` (set), `TOPIC #42Gyeongsan :` (clear)
- **`INVITE <nickname> <channel>`** — `INVITE bob #vip` (`341 RPL_INVITING` + invite notice to `bob`)
- **`KICK <channel> *( "," <channel> ) <user> *( "," <user> ) [<comment>]`** — `KICK #42Gyeongsan bob :rule violation`
- **`MODE <channel> *( ( "-" / "+" ) *<modes> *<modeparams> )`** — `MODE #42Gyeongsan` (query `324`), `MODE #42Gyeongsan +itkl s3cr3t 10`, `MODE #42Gyeongsan +o bob`, `MODE #42Gyeongsan -kl s3cr3t`
