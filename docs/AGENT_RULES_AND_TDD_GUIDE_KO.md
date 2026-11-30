# 에이전트 규칙 및 TDD 스킬 한글 설명서

> 이 문서는 AI 에이전트가 읽는 영문 설정 파일 두 개의 **한글 번역 및 설명본**입니다.  
> 실제 에이전트 동작은 아래 원본 파일들이 제어합니다:
> - 루트 규칙(항상 자동 적용): [`AGENTS.md`](../AGENTS.md)
> - TDD 스킬(작업 시 활성화): [`.agents/skills/tdd-embedded-cpp/SKILL.md`](../.agents/skills/tdd-embedded-cpp/SKILL.md)

---

## 1. 루트 규칙 (`AGENTS.md`)

새 대화를 열 때마다 에이전트에게 **항상 자동으로 적용**되는 프로젝트 공통 가드레일입니다.

### 아키텍처 및 TDD 워크플로우
* 티켓을 코칭·계획·구현할 때는 항상 `docs/ARCHITECTURE_AND_SPRINT.md`를 따르고 `tdd-embedded-cpp` 스킬을 활성화한다.
* 파일을 수정하기 전에 항상 사용자의 작업 모드를 확인한다:
  * **코치 모드(Coach Mode)**: 한 단계씩 안내하며, 사용자가 명시적으로 요청하기 전에는 코드나 테스트를 대신 수정하지 않는다.
  * **공동 구현 모드(Co-Implementation Mode)**: 먼저 함수 단위의 ZOMBIES Test List를 제시하고, 이후에는 철저히 사용자 페이스로 진행한다. 한 번에 여러 테스트나 파일을 몰아서 생성하지 않고, **사용자가 명시적으로 요청한 딱 한 단계(함수 1개당 Red → Green → Refactor 1사이클)**만 작성해 `make -C test run`으로 검증한다.

### C++98 및 경계 제약사항
* `-Wall -Wextra -Werror -std=c++98`을 엄격히 준수한다 (경고 0개, CppUTest 기준 메모리 누수 0개).
* B파트(`IrcProtocol`, 도메인, 커맨드)는 OS 헤더(`<sys/socket.h>`, `<poll.h>`, `<unistd.h>`, `<fcntl.h>`)와 직접적인 `std::time()` 호출로부터 완전히 격리하고, 반드시 `ISender`와 `IClock`을 경유한다.
* 클래스 수명주기 및 소유권 정책 (C++98):
  * **자원 소유 클래스** (힙 포인터, OS 핸들): **RAII**(소멸자에서 해제)를 강제하고, 구현하지 않은 `private` 복사 생성자와 복사 대입 연산자로 복사를 금지한다.
  * **값 / 도메인 클래스** (STL·값 멤버만 보유): **Rule of Zero**를 기본으로 한다 (명시적 **OCF**를 사용하는 경우 복사 생성, 복사 대입, 자기 대입을 테스트로 검증한다).
  * **순수 인터페이스**: `virtual ~Interface() {}`를 제공한다.
  * 기본 타입 멤버(`int`, `bool`, `std::size_t`, `std::time_t`, 원시 포인터)는 항상 생성자의 멤버 초기화 리스트에서 초기화한다.
* 네이밍 컨벤션:
  * 클래스명 / 파일명: `UpperCamelCase`
  * 메서드 / 함수 / 지역변수: `lowerCamelCase`
  * `private` 멤버 변수: `_lowerCamelCase`
* Git 커밋, 푸시, PR, 머지는 사용자가 명시적으로 요청하지 않는 한 사람이 주도한다.

---

## 2. TDD 스킬 (`.agents/skills/tdd-embedded-cpp/SKILL.md`)

`tdd-embedded-cpp` 스킬의 메타데이터와 단계별 실행 절차입니다.

* **이름**: `tdd-embedded-cpp`
* **발동 조건(Description)**: *TDD for Embedded C* 워크플로우(ZOMBIES Test List 및 3.7 Test-Driven Developer State Machine)에 따라 CppUTest로 C++98 TDD를 안내·실행한다. 이 프로젝트에서 TDD 티켓을 개발·코칭하거나, Test Double(Spy/Stub)로 단위 테스트를 작성하거나, OS 의존성에서 격리된 프로토콜/도메인 클래스를 구현할 때 사용한다.

### 운영 모드 (Operating Mode)
사용자가 **코치 모드**를 원하는지 **공동 구현 모드**를 원하는지 확인한다:
* **코치 모드** (사용자가 코드/테스트 직접 작성): 한 번에 작은 한 단계씩 안내한다 (Test List → Red → Green → Refactor). 명시적 요청 전에는 코드나 테스트를 작성·수정하지 않는다.
* **공동 구현 모드** (사용자가 코드 작성을 위임): 먼저 함수 단위 ZOMBIES Test List를 제안한 뒤, **각 단계마다** 사용자의 명시적 요청을 기다려 한 번에 작은 테스트 또는 구현 1단계(함수 1개씩)만 작성한다. 명시적 요청 없이 여러 테스트나 프로덕션 파일을 한 턴에 몰아서 생성하지 않는다.

### 단계별 워크플로우 (Step-by-Step Workflow)

#### 1. Test List 계획 (ZOMBIES)
테스트 파일을 최상위 `Z`/`O`/`M`/`B`/`I`/`E` 섹션으로 나누지 않고 **함수 또는 기능 단위**로 구성한다. 한 번에 **함수 1개씩**(예: `getCommand()`나 `paramCount()` 전에 `getPrefix()`만 단독으로) 테스트하며, 각 함수/기능 내부 체크리스트로 ZOMBIES를 적용한다:

> **공식 레퍼런스**: `include/IrcCaseMapping.hpp`, `src/IrcCaseMapping.cpp`, `test/IrcCaseMappingTest.cpp`의 스타일을 따른다 (함수 1개당 1테스트 사이클, 비직관적 규칙 위 RFC/ABNF 주석, 각 함수 테스트 내 ZOMBIES 커버리지, `.cpp` 내 선언적 `static` 헬퍼 구성).
* **Z (Zero)**: 빈 입력, 0개 항목, 초기 상태
* **O (One)**: 가장 단순한 유효 단일 케이스
* **M (Many)**: 다수 항목, 반복 호출, 브로드캐스트
* **B (Boundaries)**: 정확한 최소/최대 경계값 (길이, 파라미터 개수, 엣지 값)
* **I (Interface definition)**: 깔끔한 시그니처, `const` 정확성, 전방 선언 확인
  * 테스트를 작성하기 전에 클래스 성격을 먼저 분류한다: **값 객체**(기본 **Rule of Zero**, 또는 복사/대입/자기대입 테스트를 동반한 명시적 OCF), **자원 소유자**(RAII 소멸자 정리 + 미구현 `private` 복사 생성자/대입 연산자), **순수 인터페이스**(`virtual ~Interface() {}`).
* **E (Exceptional behavior)**: 잘못된 입력, 금지 바이트(예: `NUL`), 에러 코드
* **S (Simple scenarios)**: 복합 흐름을 조합하기 전에 가장 단순한 동작부터 키워나감

직관적이지 않은 프로토콜 규칙(예: RFC 조항 인용이나 ABNF 문법)은 해당 테스트 바로 위에 주석으로 기록한다.

#### 2. 3.7 Test-Driven Developer State Machine 준수
로직이 있는 단위는 처음부터 전체 구현으로 건너뛰지 않고 명시적인 실패 단계를 순서대로 밟는다:
1. **테스트 작성 (`Write the test`)**: `test/*Test.cpp`에 작은 테스트 1개를 추가한다. 새 테스트 파일을 만들었다면 `test/Makefile`의 `TEST_SRCS`도 갱신한다.
2. **컴파일 통과 (`Make the test compile`)**: 심볼 누락으로 컴파일이 실패하는 것을 확인한 뒤, 헤더 선언만 추가한다.
3. **링크 통과 (`Make the test link`)**: `test/Makefile`의 `PROD_SRCS`에 `../src/<File>.cpp`를 추가하고, 최소한의 더미 구현(예: `return false;`, `return "";`)을 작성한다.
4. **런타임 Red 확인 (`New test fails`)**: `make -C test run`을 실행해 테스트가 기대한 단언(assertion) 값 불일치로 실패하는지 확인한다.
5. **테스트 통과 (`Make the test pass` — Green)**: `-Wall -Wextra -Werror` 경고 없이 모든 테스트를 통과하는 가장 단순한 `-std=c++98` 코드를 작성한다.
   *(단, 1줄짜리 단순 Test Double 스텁의 경우에는 컴파일 에러에서 바로 Green으로 넘어가도 무방하다.)*

#### 3. 리팩터링 및 검증 (Refactor & Verify)
Green 도달 후 다음을 수행한다:
* 중복과 불필요한 복사를 제거하고, `.cpp` 파일은 위에서 아래로 읽히는 논증 순서로 구획한다 — 공개 함수 하나가 길어질 때는 응집된 하위 논증을 이름 있는 보조정리 구획(예: `// toUpper`, `// isValidCommand`)으로 먼저 묶어 배치하고, 맨 아래 본 함수 구획(예: `// MessageParser::parse`)이 이를 사용하도록 구성한다 (전방 선언 및 범용 `helpers` 구획 지양).
* 유효성 검증 로직은 **선언적 명제 조합(논증형 스타일)**(작은 `static bool` 헬퍼들을 `&&`로 연결)을 선호하되, 단락 평가(short-circuit)가 `str[0]` 같은 인덱스 접근을 보호할 수 있도록 항상 길이/빈 문자열 검사를 맨 앞에 둔다. 단, 커서 기반 파싱처럼 순차적/상태성 로직을 함수로 쪼개기 어색할 때는 억지로 분할하지 않고 본문을 간결하게 유지한 채 **함수 바로 위에 `&&` 형태의 요약 주석 블록**(`/** stepA && stepB && stepC */`)으로 논증 흐름을 표현한다.
* OS·소켓·시간 경계를 순수 인터페이스(`ISender`, `IClock`, `IProtocol`) 뒤에 격리하고, 도메인/프로토콜 코드에 OS 헤더(`<sys/socket.h>`, `<poll.h>`, `<unistd.h>`, `<fcntl.h>`)가 포함되지 않았는지 확인한다.
* 사이클/티켓을 닫기 전에 클래스 수명주기 불변식을 점검한다:
  * **초기화**: 모든 기본 타입 멤버(`int`, `bool`, `std::size_t`, `std::time_t`, 원시 포인터)가 생성자의 멤버 초기화 리스트에서 초기화되었는지 확인한다.
  * **RAII 및 복사 금지**: `new` 포인터나 OS 자원을 소유한 클래스는 소멸자에서 해제하고(CppUTest 내장 누수 검사로 RAII 검증), 복사 생성자/대입 연산자를 정의 없이 `private`으로 선언했는지 확인한다.
  * **복사 일관성**: 값 객체는 기본적으로 Rule of Zero를 유지하며, 명시적 OCF를 구현한 경우 모든 필드가 복사되고 복사/대입/자기대입 테스트로 검증되었는지 확인한다.
* `make -C test run`을 다시 실행해 경고 0개, CppUTest 메모리 누수 0개로 전체 테스트 통과를 확인한다.
  *(만약 `CPPUTEST_HOME`이 에이전트 샌드박스 외부에 있어 샌드박스 안에서 `-lCppUTest` 링크가 실패한다면, `c++ -Wall -Wextra -Werror -std=c++98 -Iinclude -fsyntax-only <파일>`로 C++98 컴파일을 검증하고 사용자에게 로컬 터미널에서 `make -C test run` 실행을 요청한다.)*

#### 4. C++98, CppUTest & RFC 실전 가드레일
* **CppUTest 매크로 타입 일치**: 부호 있는 정수(`int fd`, `std::time_t`)는 `LONGS_EQUAL`, `size_t`(`.size()`)는 `UNSIGNED_LONGS_EQUAL`, `std::string`은 `STRCMP_EQUAL(..., str.c_str())`을 사용한다.
* **부모 인터페이스 포인터를 통한 검증**: Test Double 테스트에서는 `ISender*` / `IClock*` 포인터로 호출해 C++98(`override` 키워드 부재)에서 가상 함수 오버라이드 누락이나 `const` 불일치를 잡아낸다.
* **독립 컴파일 가능한 헤더 & 전방 선언**: 포인터로만 참조하는 의존성(예: `IProtocol.hpp`의 `class ISender;`)은 전방 선언하고, 직접 사용하는 표준 헤더(`<string>`, `<ctime>`)는 IWYU 원칙대로 직접 포함해 모든 헤더가 단독으로 컴파일되도록 한다.
* **로케일·UB 안전 문자 검사**: `char` 원본을 `<cctype>`(`std::tolower`, `std::isalpha`, `std::isdigit`)에 직접 넘기지 않고, 명시적 ASCII 범위 비교를 쓰거나 `unsigned char`(`static_cast<unsigned char>(c)`)로 캐스팅해 비교한다 (특히 비 7-bit ASCII `> 0x7F` 거부 시 필수).
* **NUL 및 16진수 이스케이프 문자열 함정 방지**:
  * `\0`이 포함된 C 문자열 리터럴로 길이 지정 없이 `std::string`을 초기화하지 않는다 (`std::string("\0...", len)` 또는 `std::string("a") + '\0' + 'b'` 사용).
  * 16진수 이스케이프 뒤에 16진수 문자(`0-9`, `a-f`, `A-F`)가 올 때는 리터럴을 분리한다 (`"#a\x07b"` 대신 `"#a\x07" "b"`).
* **RFC ABNF vs 주석 불일치 점검**: RFC 2812 §2.3.1의 알려진 ABNF/주석 불일치(`chanstring`의 `BELL` `0x07`, `key`의 `FF` `'\f'` `0x0C` 등)를 주의하고, RFC 본문 주석에서 제외한 문자를 빠짐없이 테스트한다.
