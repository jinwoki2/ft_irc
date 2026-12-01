---
name: tdd-embedded-cpp
description: >-
  Guides and executes C++98 TDD with CppUTest following the "TDD for Embedded C"
  workflow (ZOMBIES Test List and 3.7 Test-Driven Developer State Machine). Use
  when developing or coaching TDD tickets in this project, writing unit tests
  with Test Doubles (Spy/Stub), or implementing protocol/domain classes
  isolated from OS dependencies.
---

# TDD for Embedded C (C++98 + CppUTest)

## Operating Mode

Check whether the user wants **Coach Mode** or **Co-Implementation Mode**:

- **Coach Mode** (user writes code/tests): Guide one small step at a time (Test List -> Red -> Green -> Refactor). Do not write or edit code/tests unless explicitly requested.
- **Co-Implementation Mode** (user delegates writing): Propose the per-function ZOMBIES Test List first, then wait for the user's explicit request for **each** step. Write only one small test or implementation step at a time (one function per cycle) — never batch multiple tests or production files in a single turn unless explicitly asked.

## Step-by-Step Workflow

### 1. Plan the Test List (ZOMBIES)

- **Start with behavior/rules, not data holders**: Begin each ticket's TDD cycle with functions that enforce rules, validation, parsing, or state transitions (e.g., `MessageParser::parse()`, `Client::tryCompleteRegistration()`, `Channel::canJoin()`), rather than passive value-object getters/setters. Add data-class methods only as behavior tests require them.

Organize tests **by function or feature** (not by top-level `Z`/`O`/`M`/`B`/`I`/`E` file sections). Test **one function at a time** (e.g., `parse()` simple command before prefix/trailing/limits), using ZOMBIES as the checklist inside each function/feature:

> **Canonical Reference**: Follow the style of `include/IrcCaseMapping.hpp`, `src/IrcCaseMapping.cpp`, and `test/IrcCaseMappingTest.cpp` (one function per test cycle, RFC/ABNF comments above non-obvious rules, ZOMBIES coverage inside each function's tests, and declarative `static` helpers in `.cpp`).

- **Z**ero: Empty inputs, zero items, initial state.
- **O**ne: Simplest valid single case.
- **M**any: Multiple items, repeated calls, broadcasts.
- **B**oundaries: Exact min/max limits (lengths, param counts, edge values).
- **I**nterface definition: Confirm clean signatures, `const` correctness, and forward declarations.
  - Classify the class upfront before writing tests: **Value object** (default **Rule of Zero**, or explicit OCF with copy/assignment/self-assignment tests), **Resource owner** (RAII destructor cleanup + unimplemented `private` copy ctor/assignment), or **Pure interface** (`virtual ~Interface() {}`).
- **E**xceptional behavior: Invalid inputs, forbidden bytes (e.g., `NUL`), error codes.
- **S**imple scenarios: Grow from simplest behavior before combining complex flows.

Document non-obvious protocol rules (e.g., RFC section quotes or ABNF) directly above the corresponding tests.

### 2. Follow the 3.7 Test-Driven Developer State Machine

For logic-bearing units, walk through the explicit failure states instead of jumping straight to the full implementation:

1. **Write the test**: Add one small test in `test/*Test.cpp`. Update `test/Makefile` (`TEST_SRCS`) when adding a new test file.
2. **Make the test compile**: Confirm compilation fails for the missing symbol, then add only the header declaration.
3. **Make the test link**: Update `test/Makefile` (`PROD_SRCS` using `../src/<File>.cpp`) and add a minimal dummy implementation (e.g., `return false;` or `return "";`).
4. **Confirm runtime Red (`New test fails`)**: Run `make -C test run` and verify the test fails for the expected assertion value.
5. **Make the test pass (Green)**: Write the simplest `-std=c++98` code that passes all tests without warnings (`-Wall -Wextra -Werror`).
   *(For trivial 1-line Test Double stubs, moving from compilation error directly to Green is acceptable.)*

### 3. Refactor & Verify

After reaching Green:

- Eliminate duplication and unnecessary copies; organize `.cpp` sections in top-to-bottom proof order — group cohesive sub-arguments into named lemma sections (e.g., `// toUpper`, `// isValidCommand`) above the main public function section (e.g., `// MessageParser::parse`) so each section reads from its `static` premises to its conclusion without forward declarations or catch-all `helpers` buckets.
- Prefer declarative predicate composition for validation logic (small `static bool` helpers combined with `&&`), always placing length/non-empty checks first so short-circuit evaluation guards index access like `str[0]`. When sequential/stateful logic (e.g., cursor-based parsing) does not split cleanly into `&&`-chained functions without forced fragmentation, keep the body direct and express the logical flow in a concise `&&`-style doc comment directly above the function (e.g., `/** stepA && stepB && stepC */`).
- Keep OS/socket/time boundaries isolated behind pure interfaces (`ISender`, `IClock`, `IProtocol`) and verify domain/protocol code includes no OS headers (`<sys/socket.h>`, `<poll.h>`, `<unistd.h>`, `<fcntl.h>`).
- Verify class lifecycle invariants before closing a cycle/ticket:
  - **Initialization**: Every primitive member (`int`, `bool`, `std::size_t`, `std::time_t`, raw pointer) is initialized in the constructor's member initializer list.
  - **RAII & non-copyable owners**: Classes owning `new` pointers or OS resources release them in the destructor (rely on CppUTest's built-in leak check to verify RAII) and declare copy ctor/assignment `private` without definitions.
  - **Copy consistency**: Value objects maintain Rule of Zero by default; if explicit OCF is implemented, all fields are copied and verified by copy/assignment/self-assignment tests.
- Re-run `make -C test run` to confirm all tests pass with zero warnings and zero CppUTest memory leaks.
  *(If `CPPUTEST_HOME` resides outside the agent sandbox so linking `-lCppUTest` fails in sandboxed runs, verify C++98 compilation with `c++ -Wall -Wextra -Werror -std=c++98 -Iinclude -fsyntax-only <file>` and ask the user to run `make -C test run` locally.)*

### 4. C++98, CppUTest & RFC Practical Guardrails

- **CppUTest macro matching**: Use `LONGS_EQUAL` for signed integers (`int fd`, `std::time_t`), `UNSIGNED_LONGS_EQUAL` for `size_t` (`.size()`), and `STRCMP_EQUAL(..., str.c_str())` for `std::string`.
- **Verify through base interface pointers**: In Test Double tests, call via `ISender*` / `IClock*` so C++98 catches missing virtual overrides or `const` mismatches.
- **Self-contained headers & forward declarations**: Forward-declare pointer-only dependencies (e.g., `class ISender;` in `IProtocol.hpp`) and follow IWYU (`#include <string>`, `#include <ctime>`) so every header compiles standalone.
- **Locale/UB-safe character checks**: Avoid `<cctype>` (`std::tolower`, `std::isalpha`, `std::isdigit`) on raw `char`; use explicit ASCII range checks or cast to `unsigned char` (`static_cast<unsigned char>(c)`), especially when rejecting non-7-bit ASCII (`> 0x7F`).
- **NUL & hex-escape string pitfalls**:
  - Never initialize `std::string` from a C-string literal containing `\0` without an explicit length; use `std::string("\0...", len)` or `std::string("a") + '\0' + 'b'`.
  - Split hex escape literals followed by hex digits (`"#a\x07" "b"`, not `"#a\x07b"`).
- **RFC ABNF vs. prose checks**: Watch for known RFC 2812 §2.3.1 ABNF/comment discrepancies (e.g., `BELL` `0x07` in `chanstring`, `FF` `'\f'` `0x0C` in `key`) and test every character excluded by the RFC prose comment.
