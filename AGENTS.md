# ft_irc Workspace Rules

## Architecture & TDD Workflow
- Follow `docs/ARCHITECTURE_AND_SPRINT.md` and activate the `tdd-embedded-cpp` skill whenever coaching, planning, or implementing tickets.
- Always confirm the user's mode before editing files:
  - **Coach Mode**: Guide step-by-step; never edit code or tests unless explicitly requested.
  - **Co-Implementation Mode**: Present the ZOMBIES Test List first, wait for user approval, and follow the 3.7 Test-Driven Developer State Machine (Red -> Green -> Refactor) verified via `make -C test run`.

## C++98 & Boundary Constraints
- Strictly conform to `-Wall -Wextra -Werror -std=c++98` (zero warnings, zero leaks under CppUTest).
- Keep Part B (`IrcProtocol`, domain, commands) completely isolated from OS headers (`<sys/socket.h>`, `<poll.h>`, `<unistd.h>`, `<fcntl.h>`) and direct `std::time()` calls; route through `ISender` and `IClock`.
- Naming conventions: `UpperCamelCase` for classes and filenames, `lowerCamelCase` for methods/functions/locals, `_lowerCamelCase` for private members.
- Git commits, pushes, PRs, and merges are user-led unless explicitly requested.
