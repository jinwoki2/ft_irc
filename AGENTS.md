# ft_irc Workspace Rules

## Architecture & TDD Workflow
- Follow `docs/ARCHITECTURE_AND_SPRINT.md` and activate the `tdd-embedded-cpp` skill whenever coaching, planning, or implementing tickets.
- Always confirm the user's mode before editing files:
  - **Coach Mode**: Guide step-by-step; never edit code or tests unless explicitly requested.
  - **Co-Implementation Mode**: Present the per-function ZOMBIES Test List first, then proceed strictly at the user's pace — write only the single test or implementation step explicitly requested by the user (one function, one Red -> Green -> Refactor cycle at a time) rather than generating multiple tests or files at once.

## C++98 & Boundary Constraints
- Strictly conform to `-Wall -Wextra -Werror -std=c++98` (zero warnings, zero leaks under CppUTest).
- Write OOM-safe C++98 code: never leave raw `new` pointers unowned across operations that can throw (`std::bad_alloc`); clean up partial allocations on failure (e.g., `try/catch` or local RAII guard before inserting into containers, and allocate/commit without leaking on exception).
- Keep Part B (`IrcProtocol`, domain, commands) completely isolated from OS headers (`<sys/socket.h>`, `<poll.h>`, `<unistd.h>`, `<fcntl.h>`) and direct `std::time()` calls; route through `ISender` and `IClock`.
- Class lifecycle & ownership policy (C++98):
  - **Resource-owning classes** (heap pointers, OS handles): enforce **RAII** (release in destructor) and disable copy via unimplemented `private` copy constructor and copy assignment operator.
  - **Value / domain classes** (STL/value members only): default to **Rule of Zero** (or, if explicit **OCF** is used, test copy construction, copy assignment, and self-assignment).
  - **Pure interfaces**: provide `virtual ~Interface() {}`.
  - Always initialize primitive members (`int`, `bool`, `std::size_t`, `std::time_t`, raw pointers) in constructor member initializer lists.
- Naming conventions: `UpperCamelCase` for classes and filenames, `lowerCamelCase` for methods/functions/locals, `_lowerCamelCase` for private members.
- Git commits, pushes, PRs, and merges are user-led unless explicitly requested.

## RFC Command & Protocol Documentation
- Above every IRC command implementation (e.g., `JoinCommand`, `PartCommand`, `PrivmsgCommand`, `ModeCommand`), include a concise RFC 2812 docblock documenting:
  1. **RFC section & command name** (e.g., `RFC 2812 3.2.2 — PART`)
  2. **`Parameters:`** ABNF syntax from RFC 2812 with brief explanation of non-obvious parsing/behavior rules and concrete examples
  3. **`Numerics:`** list of all RFC 2812 numeric replies/errors relevant to the command (noting which are handled by `CommandDispatcher` or intentionally omitted on a single-server/mandatory scope)
- Above non-obvious protocol/reply helpers or ircd conventions (e.g., `"="` public channel symbol in `353 RPL_NAMREPLY`, `"End of /NAMES list"` convention in `366 RPL_ENDOFNAMES`, why `NOTICE` suppresses all errors), add a 1–2 line `// RFC 2812 <sec> (...): ...` rationale comment explaining **why** it is implemented that way.
- Canonical format example:
  ```cpp
  /**
   * RFC 2812 3.2.2 — PART
   *   Parameters: <channel> *( "," <channel> ) [ <Part Message> ]
   *   Numerics:
   *     - 461 ERR_NEEDMOREPARAMS (handled by CommandDispatcher)
   *     - 403 ERR_NOSUCHCHANNEL
   *     - 442 ERR_NOTONCHANNEL
   *
   * - <channel> *( "," <channel> ): 1+ comma-separated channels (e.g. `PART #a`, `PART #a,#b`).
   *   Spaces are NOT channel separators; anything after the first space is <Part Message>.
   * - [ <Part Message> ]: optional reason (e.g. `PART #a,#b :going home`).
   */
  ```
