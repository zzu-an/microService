# Copilot Instructions for This Repository

## Build, Test, and Lint Commands

- **Build:**
  - Use CMake: `cmake . && make`
- **Test:**
  - All tests: `ctest` or `make test`
  - Single test: `./microtest --gtest_filter=<TestName>` (GoogleTest syntax)
- **Lint:**
  - No linting commands or configs found.

## High-Level Architecture

- **C++20 microservice framework** with coroutine-centric async design.
- **Key modules (by directory):**
  - `coro/`: Coroutine support (executors, futures, sync primitives)
  - `log/`: Logging utilities (static logger, level filtering, file/function/line context)
  - `test/`: GoogleTest-based tests
  - Other directories (Business, event, pool, routes, service, socket, timer, util) are named for standard microservice concerns but may not all be present or may be generated/virtual.
- **Entry point:** `main.cc` is a stub; main logic is modular or test-driven.

## Key Conventions

- **Async/Coroutines:**
  - Uses C++20 coroutines (`co_await`, `co_yield`, `future_t`, `std::coroutine_handle`).
  - Coroutines are structured around executors, futures, and sync primitives (see `coro/readme.md`).
- **Logging:**
  - Use `LoggerSingle` for logging with log level, file/function/line info, and static output (default: `std::cout`).
- **Testing:**
  - Use GoogleTest for all tests. Filter tests with `--gtest_filter`.
- **Naming:**
  - Classes: PascalCase
  - Variables: snake_case or lowerCamelCase
  - Enums: PascalCase
- **Error Handling:**
  - Use standard C++ exceptions (e.g., `throw std::runtime_error`).

## Additional Notes

- For coroutine details, see `coro/readme.md` (Chinese):
  - Coroutines are divided into executor, future, and sync components.
- No AI assistant config files (Claude, Cursor, etc.) or additional conventions found.
