# AGENTS.md

This file provides guidance to coding agents working in this repository.

## Overview

ANARI-SDK is the Khronos Group's implementation of the ANARI rendering API — a vendor-neutral, scene-graph-based API for 3D rendering. The SDK provides the core frontend library, reference device implementations, test infrastructure, and utilities for downstream device implementors.

## Build Commands

```bash
# Configure (typical development build)
mkdir build && cd build
cmake -DBUILD_EXAMPLES=ON -DBUILD_TESTING=ON -DBUILD_HELIDE_DEVICE=ON ..

# Build
cmake --build . --config Release

# Install to a prefix
cmake --install . --prefix /path/to/install

# Run all tests (render tests require ANARI_LIBRARY=helide)
ANARI_LIBRARY=helide ctest

# Run specific test categories
ctest -R unit_test
ANARI_LIBRARY=helide ctest -R render_test
ctest -R anariTutorial

# Run a single unit test binary directly (after building)
./tests/anariUnitTests
```

Key CMake options:
- `BUILD_SHARED_LIBS` (ON) — shared vs. static libraries
- `BUILD_VIEWER` (OFF) — requires SDL3 or GLFW
- `BUILD_CTS` (OFF) — conformance test suite, requires Python 3.9+
- `BUILD_HELIDE_GPU_DEVICE` (OFF) — GPU-accelerated example device, requires SDL3 3.2+ and glslangValidator
- `BUILD_REMOTE_DEVICE` (OFF) — experimental MPI/network device
- `BUILD_HDANARI` (OFF) — experimental OpenUSD Hydra delegate
- `BUILD_HALCYON_DEVICE` (OFF) — Embree/ISPC CPU device with a path tracer, requires an ISPC compiler and CMake 3.19
- `BUILD_HYDRA_DEVICE` (OFF) — `hydra` device rendering through OpenUSD Hydra render delegates, requires OpenUSD
- `BUILD_PTC_DEVICE` (OFF) — `ptc` MPI data-parallel compositing device, requires MPI and oneTBB 2021.6+
- `BUILD_GUARD_DEVICE` (OFF) — `guard` device that runs another device in a host process, Linux with glibc 2.39+
- `BUILD_CAT` (OFF) — capability analysis tool

## Code Style

C99 and C++17 are required. A `.clang-format` file enforces Google style with an 80-column limit and 2-space indentation. Run `clang-format -i <file>` before committing changes to C/C++ source.

## Architecture

### Layered Design

```
Application Code
    ↓  (anari.h C API)
Frontend Library  (src/anari/)
    ↓  (DeviceImpl / LibraryImpl interfaces)
Helium Base Layer (src/helium/)   ← optional but recommended
    ↓
Concrete Device  (e.g., src/devices/helide/)
    ↓
Rendering Backend (e.g., Embree for helide)
```

### Key Components

**`src/anari/`** — The core frontend library. Exposes the public `anari.h` C API, handles device loading via `anariLoadLibrary()`, and provides C++ convenience wrappers. Some source files here are generated from JSON specs by `code_gen/`.

**`src/helium/`** — Optional base abstractions for device implementors. Provides `BaseDevice`, `BaseObject`, `BaseArray`, `BaseFrame`, and utilities for parameter management, deferred commits, timestamp tracking, and property queries. Most device implementations should build on Helium rather than implementing raw interfaces.

**`src/devices/helide/`** — The reference ray-tracing device built on Intel Embree. Implements the full ANARI object hierarchy (geometries, materials, lights, cameras, renderers, volumes, spatial fields, samplers). Study this as the canonical example of a Helium-based device.

**`src/devices/helide_gpu/`** — An in-progress GPU-accelerated example device built on SDL3's cross-platform GPU abstraction. Uses a dedicated GPU thread for all SDL3_gpu commands, compiles GLSL shaders to SPIR-V at build time, and supports SSAO post-processing. Requires SDL3 3.2+, `glslangValidator`, and optionally `spirv-cross` for Metal/MSL support.

**`src/devices/halcyon/`** — An Embree/ISPC CPU device: a `preview` renderer modelled on helide (it shades in ISPC rather than C++), whose default mode shades like OpenUSD Storm as helide_gpu does (helide's shading is its `eyeLight` mode), and a `quality` path tracer ported from Typhoon with MaterialX materials. Built and tested on Linux and Windows. Its ctests are named `halcyon::<name>`; its own guide is `src/devices/halcyon/AGENTS.md`. It shares the `anari_embree` target with helide: `cmake/anari_embree.cmake` defines `anari_embree_target()`, which each device calls, and which adds `cmake/anari_embree/` (its `CMakeLists.txt`, `include/anari_embree/parallel_for.h` and `include/anari_embree/tasking.h`) once per build. The SDK's build and its installed `anariConfig.cmake` both include the module, so it works the same in the SDK's tree and for a device built alone. That target uses an installed Embree 4.3+ with TBB when `find_package()` finds both (CI downloads Embree's release packages for this: `.github/actions/install_embree`) and otherwise builds Embree from source with its internal tasking (an Embree with no debug build, as the release packages are, has Debug builds link TBB's release runtime too, as two TBBs in one process crash); device code calls `anari_embree::parallel_for()`, which dispatches to whichever tasking system that is, and can hold an `anari_embree::TaskingLifetime`, which on destruction waits for TBB's worker threads so that none outlives a device's unloaded library (helide and halcyon do).

**`src/devices/hydra/`** — A device that renders through OpenUSD Hydra render delegates (Storm, HdEmbree, ...), one device subtype per delegate; the reverse of hdAnari. Requires OpenUSD. Its end-to-end tests are named `hydra_*` and need an X display (they are reported as skipped without one). See its README for known limitations.

**`src/devices/ptc/`** — A wrapper device for data-parallel rendering with MPI (`KHR_DATA_PARALLEL_MPI`): each rank renders its own data with a wrapped device (`helide` by default, chosen with the `wrappedLibrary` device parameter or `PTC_ANARI_LIBRARY`), and ptc composites the frames by depth on the CPU onto rank 0 of the frame's communicator. Built on Helium; requires MPI and oneTBB 2021.6+. Its MPI tests are named `ptc_*`, run under `mpiexec` and need helide (`BUILD_HELIDE_DEVICE`). Usage and compositing semantics are in its `README.md`.

**`src/devices/guard/`** — A wrapper device that runs another device (the *wrapped* device, named by the device subtype as `[subtype@]library` or by `ANARI_GUARD_WRAPPED_DEVICE`) in a child process, `anariGuardHost`, so that a crash in that device does not end the application: the application gets one fatal status message and every later call is a no-op. Not built on Helium's object model (it implements `DeviceImpl` directly; the host uses Helium's `TaskQueue`). Linux only, glibc 2.39+, no dependencies outside the SDK. Its tests are named `guard_*` and need helide (`BUILD_HELIDE_DEVICE`); `ctest -L death` covers device death and `ctest -L acceptance` compares `anariRenderTests` through it with in-process. Behaviour, differences from in-process and the design are in its `README.md`.

**`src/devices/debug/`** — A passthrough wrapper device that validates API usage without modifying rendering behavior.

**`src/devices/sink/`** — A null device that accepts all API calls and discards them. Useful for benchmarking API overhead in isolation.

**`src/devices/capture/`** — A device that renders nothing and writes, per frame, a canonical text snapshot (a *capture*) of the committed object graph the frame can reach, so an application can test exactly what it hands ANARI. It also builds the capture diff library (`anari_capture_diff`) and tool (`anariCaptureDiff`) in `diff/`, which compare two captures by walking both graphs. Built on Helium. The capture format is documented in its `README.md`; its tests are `unit_test::capture::*`.

**`src/anari_test_scenes/`** — Procedurally generated test scenes (categories: demo, test, perf, file-based). Used by the viewer, CAT, and CTS.

**`src/anari_viewer/`** — ImGUI-based interactive viewer library. Shared by viewer examples; supports SDL3 and GLFW backends.

**`code_gen/`** — Python scripts that generate device query implementations and wrapper code from JSON specification files. Run these when the ANARI spec changes. Key scripts:
- `generate_queries.py <device_definitions.json>` — generates object/parameter query implementations for a device
- `generate_headers.py` — regenerates public C/C++ headers from the spec
- Downstream devices invoke `anari_generate_queries()` in CMake (provided via the `code_gen` find_package component) rather than calling scripts directly.

**`cts/`** — Conformance Test Suite. A self-contained C++ tool, `anariCts` (entry point `cts/src/main.cpp`, built with `BUILD_CTS=ON`), renders each test, scores it against generated ground truth, and reports on the results tree (`report`: text and interactive HTML — ADR-0008); a thin Python layer (`ctsReport.py`) is retained only for a PDF. The harness/runner/Test definitions under `src/anari_test_scenes/cts/` compile into the internal static `anari_cts_core` target; `anariCts` and `anariCatalogTests` link that core. (The former pybind11/Python orchestration was removed.)

### Object Commit Model

ANARI uses an explicit commit model: objects are modified via `anariSetParameter()` and changes take effect only after `anariCommitParameters()`. In Helium, `BaseObject::commitParameters()` is the override point. The `ParameterizedObject` base tracks which parameters have been set and provides typed `getParam<T>()` accessors.

### Device Loading

Devices are loaded as shared libraries at runtime via `anariLoadLibrary("helide", ...)`. The library must export `anari_library_helide_entrypoint` (using the `ANARI_DEFINE_LIBRARY_ENTRYPOINT` macro). The `ANARI_LIBRARY` environment variable can override which library is loaded.

## Testing

Unit tests use **Catch2** and live in `tests/unit/`. They test Helium internals (`AnariAny`, `ParameterizedObject`, `RefCounted`) and hdAnari's USD-free helpers (e.g. `src/hdanari/rd/material/uvTextureTransform.h`), which build without OpenUSD.

Render tests in `tests/render/` compare rendered output against reference images for scenes like `cornell_box`, `gravity_spheres_volume`, `instanced_cubes`, etc. Set `ANARI_LIBRARY=helide` when running render tests.

## Utilities

**`anariInfo`** (built with `BUILD_EXAMPLES=ON`) — introspects a loaded device and prints its supported object types, parameters, and extensions. Useful for verifying device capabilities:
```bash
ANARI_LIBRARY=helide anariInfo
```

## Implementing a New Device

1. Use `examples/empty_helium_device/` as a starting template.
2. Subclass `helium::BaseDevice` and implement `commitParameters()` plus object factory methods.
3. Use `code_gen/` scripts to generate query implementation stubs from the spec.
4. Reference `src/devices/helide/` for a complete, working example.

## CI

GitHub Actions (`.github/workflows/anari_sdk_ci.yml`) runs on push/PR to `next_release` and `main`, except for changes confined to `src/devices/halcyon/`. Matrix: Ubuntu 22.04/24.04 and Windows (Release + Debug), macOS (Release only). Tests require `ANARI_LIBRARY=helide`.

The `anari` Python wheels have their own workflow (`.github/workflows/python_wheels.yml`): it builds them with cibuildwheel, runs `tests/python` on the installed wheels, and publishes them to PyPI on `v*` tags.

halcyon has its own workflow (`.github/workflows/halcyon_ci.yml`, Release builds with ISPC on Ubuntu 22.04 and on Windows with MSVC through Ninja), path-filtered to `src/devices/halcyon/` and what it builds on (helium, the frontend, `code_gen/`, `cmake/`, the root and `src/devices/` CMakeLists, the shared Embree setup). Update its `paths` if halcyon gains a dependency on another part of the SDK.
