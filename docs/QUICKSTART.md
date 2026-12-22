# Agent Quickstart

## Windows CI build

The GitHub Actions workflow is the authoritative build path. On a Windows x64 Actions runner with MSVC, CMake 3.26+, and Ninja available:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

For lifetime checks under AddressSanitizer, configure/build `windows-asan`. To run MSVC static analysis, use the `windows-analysis` preset. The presets fetch pinned SDL3 and nlohmann/json release versions through CMake FetchContent.

## CLI commands

```powershell
agent2d.exe validate --project samples/minimal/project.json
agent2d.exe test
agent2d.exe run --headless --project samples/minimal/project.json --frames 120 --seed 42
agent2d.exe run --window --project samples/minimal/project.json --frames 600
```

The executable always emits one JSON object on stdout. A validation or runtime failure sets `ok` to false and returns a nonzero process code; command-line usage errors return code 2. Headless runs default to 120 fixed steps and are bounded by a 10,000,000 object-step budget. The maximum explicit frame count is 1,000,000.

## Input limits

- Project and scene JSON files: 1 MiB each.
- Each asset file: 16 MiB; all assets in one scene: 64 MiB combined.
- Scene objects: 10,000; referenced assets: 1,024.
- Object center coordinates: [-1, 1]; dimensions: (0, 2]; velocities: [-1000, 1000].
- Referenced scene and asset paths must be relative and resolve within their project/scene directory.

These are intentional v1 limits. Expand them only with tests for both the boundary and the failure diagnostic.
