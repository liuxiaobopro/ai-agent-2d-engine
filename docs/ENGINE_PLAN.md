# C++ AI-Agent-First 2D Engine Plan

## Goal and acceptance

Deliver a Windows-first, hand-built C++ 2D engine whose primary operator is an AI agent. The repository must be verifiable from a clean GitHub checkout using GitHub Actions; a local development environment is not an acceptance prerequisite. Agent operations return JSON diagnostics and nonzero exit codes on invalid input. Fixed-step simulation, repeatable seeds, bounded execution, ownership-safe resource lifetimes, and stress tests make failures reproducible and actionable.

## Boundaries and decisions

- C++20, CMake Presets, Ninja, and MSVC on a Windows x64 runner.
- SDL3 owns platform initialization, windowing, and input. `SDL_GL_GetProcAddress` loads a small set of OpenGL calls behind a narrow renderer API.
- OpenGL renders scene objects as colored rectangles. Assets are read into bounded, owned byte buffers; image decoding and texture rendering are deferred.
- Project and scene documents use versioned JSON with strict bounds, unique object IDs, relative paths, and path-containment checks.
- `agent2d validate`, `agent2d test`, and bounded `agent2d run --headless` form the stable agent interface. Output is one JSON object per command.
- Headless simulation advances at 1/60 second, takes an explicit 64-bit seed, and reports a deterministic checksum.
- Unit/integration/self-tests and a real SDL lifecycle stress test run in CTest. GitHub Actions runs normal and MSVC AddressSanitizer configurations.
- Out of scope: 3D, editor or human-first workflows, scripting/plugins, networking, a custom physics engine, and multiple operating systems.

## Module layout

- `engine_core`: bounded project/scene/asset loading, diagnostics, and deterministic simulation.
- `engine_graphics`: SDL-loaded OpenGL entry points and rectangle drawing.
- `agent2d`: CLI parsing, JSON response contract, SDL window/input lifecycle, and self-test command.
- `samples/minimal`: versioned example project, scene, and binary asset fixture.
- `tests` and `src/test_support`: CLI integration checks; `agent2d test` covers loader, determinism, path safety, repeated runtime lifetime, and repeated SDL startup/shutdown.
- `.github/workflows/ci.yml`: Windows x64 fast build/test/smoke path, test-report artifact, build timing summary, and a sanitizer job.

## CLI and diagnostics contract

| Command | Behavior |
| --- | --- |
| `agent2d validate --project <file>` | Load and validate a project, its scene, object bounds, and referenced asset files. |
| `agent2d test` | Run the built-in focused test suite and return each passed/failed test. |
| `agent2d run --headless [--project <file>] [--frames <1..1000000>] [--seed <uint64>]` | Run a deterministic fixed-step simulation without creating a window. Defaults to 120 frames and seed 0. |
| `agent2d run --window [--project <file>] [--frames <count>] [--seed <uint64>]` | Open an SDL3/OpenGL window; Escape/close exits, or `--frames` bounds the run. |

Every command returns `schemaVersion`, `ok`, `command`, `diagnostics`, and `result`. Each diagnostic has `severity`, stable `code`, human-readable `message`, and source `path`. Exit codes are 0 for success, 1 for invalid project/runtime/test failure, and 2 for CLI usage errors. stdout contains only the JSON response.

## Delivery and verification

1. Configure with `cmake --preset windows-debug`.
2. Build with `cmake --build --preset windows-debug`.
3. Run `ctest --preset windows-debug`; this includes the self-test command, sample validation, a bounded headless smoke run, and an invalid-input JSON/exit-code check.
4. Repeat configure/build/test with `windows-asan`.
5. On the normal CI job, record configure time, clean build time, and no-op incremental build time in the job summary and upload them with the JUnit report.

GitHub Actions runs on pushes to `main`, pull requests, and manual dispatch. The existing repository is now public; the Windows workflow still needs a successful run to complete delivery verification.

## Progress against the original todos

- [x] Define module boundaries, project/scene format, CLI commands, and JSON diagnostic contract.
- [x] Add Windows C++20/CMake/Ninja bootstrap, SDL3/OpenGL and JSON dependencies, fast presets, and CI skeleton.
- [x] Implement the bounded project/scene/asset lifecycle, fixed-step simulation, basic OpenGL rectangle renderer, and SDL input/window lifecycle.
- [x] Add agent-facing validation, self-test, and deterministic headless-run commands.
- [x] Add input/path/bounds checks, repeated-lifetime tests, smoke checks, MSVC static analysis/AddressSanitizer CI, and build-time reporting.
- [x] Document the workflow, commands, diagnostics, sample format, and v1 limitations.
- [x] Publish the GitHub repository publicly.
- [ ] Verify the resulting Windows Actions build/test/smoke and AddressSanitizer runs are green.

## Risks and v1 limitations

No test suite can guarantee “no memory errors”; RAII, bounded inputs, tests, and sanitizers reduce risk. Asset bytes are loaded and owned but not decoded; the renderer draws colored rectangles only. CI results must be observed on the Windows runner because the operator does not have a local C++ toolchain. Input budgets and supported commands are listed in [QUICKSTART.md](QUICKSTART.md).
