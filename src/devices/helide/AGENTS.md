# AGENTS.md

This file provides guidance to coding agents working in this repository.

## Overview

This is the **helide** reference ray-tracing device for the ANARI SDK, built on Intel Embree. It is the canonical example of a complete Helium-based ANARI device. See the root `AGENTS.md` for SDK-wide context and build commands.

## Object Hierarchy

All helide objects inherit from `helide::Object` → `helium::BaseObject`. Each concrete type has a static `createInstance(subtype, state*)` factory method called by `HelideDevice`.

```
HelideDevice
├── Camera: Perspective, Orthographic
├── Geometry: Triangle, Sphere, Quad, Curve, Cylinder, Cone
├── Material: Matte, PBM
├── Sampler: Image1D, Image2D, Image3D, PrimitiveSampler, TransformSampler
├── SpatialField: StructuredRegularField
├── Surface (binds Geometry + Material)
├── Volume → TransferFunction1D
├── Light (base only; shading is implemented inline in Renderer)
├── World → Instance → Group → {Surface[], Volume[]}
├── Frame
└── Renderer
```

## Embree Integration

`anari_embree_target()` (the SDK's `cmake/anari_embree.cmake`, available from `find_package(anari)` too) provides the `anari_embree` CMake target, shared with halcyon (`cmake/anari_embree/CMakeLists.txt`; whichever device configures first sets it up). It uses an installed Embree 4.3+ when `find_package()` finds one and TBB (CI does, with Embree's release packages: `.github/actions/install_embree`), and otherwise fetches Embree v4.4.1 from GitHub and builds it statically with its internal tasking (`-DCMAKE_DISABLE_FIND_PACKAGE_embree=ON` forces this). `Frame::renderFrame()` loops over pixels with `anari_embree::parallel_for()` (`cmake/anari_embree/include/anari_embree/parallel_for.h`), which dispatches to TBB or Embree's internal tasking to match. `HelideGlobalState::tasking` (an `anari_embree::TaskingLifetime`, `include/anari_embree/tasking.h`) is declared ahead of `taskQueue`, so it is destroyed after the Embree device is released and the queue's thread has ended; it then waits for TBB's worker threads (`tbb::finalize`), without which unloading helide right after releasing its last device could crash a worker that was still starting. The built-from-source Embree has no API namespace (halcyon's ISPC calls the C API); its symbols are hidden instead, with the tasking library kept out of the device's dynamic symbols (`--exclude-libs`), to avoid conflicts with another Embree in the process.

**Scene hierarchy:**
- `World` owns the top-level Embree scene (`RTCScene` TLS)
- `Group` owns a bottom-level Embree scene (`RTCScene` BLS) per group of Surfaces
- Each `Geometry` subclass creates and owns an `RTCGeometry` handle
- `rtcCommitGeometry()` / `rtcCommitScene()` must be called after any geometry mutation

**Geometry types used:**
| Helide class | Embree type |
|---|---|
| Triangle | `RTC_GEOMETRY_TYPE_TRIANGLE` |
| Sphere | `RTC_GEOMETRY_TYPE_SPHERE_POINT` |
| Curve | `RTC_GEOMETRY_TYPE_ROUND_CUBIC_BSPLINE_CURVE` |
| Quad | `RTC_GEOMETRY_TYPE_QUAD` |
| Cylinder/Cone | custom triangle mesh |

## Rendering Pipeline

`Frame::renderFrame()` → async task → per-pixel `Renderer::renderSample(screen, ray, world)`:

1. `Camera::createRay(screen)` generates the primary ray
2. `rtcIntersect1(embreeScene, &rayHit, &args)` against the Embree TLS
3. On hit: look up `Surface` → `Material`; sample color/opacity via `Sampler`
4. Volume ray marching against `StructuredRegularField` if any volumes exist
5. Compose result into `PixelSample{color, depth, primID, objID, instID}`

Each queued render holds an INTERNAL reference to its frame and drops it when its job ends, after the completion callback, so a frame released without a wait (or from its own callback) is still destroyed, possibly on the worker thread; waiting on a frame only waits. So releasing a frame doesn't wait for its render (`Frame::on_NoPublicReferences()` overrides helium's wait), which a thread holding a mapped array, or the worker, couldn't do.

A frame's queued render (`m_future`, `m_renderTicket`) is guarded by the frame's own `m_renderMutex`, not its helium object lock: helide opts in to helium waiting for a frame without that lock (`Frame::waitWithoutObjectLock()`, before `anariFrameReady()` with `ANARI_WAIT` and `anariMapFrame()`), and `HelideDevice::renderFrame()` waits for the frame's previous render the same way, so another frame's completion callback can call into a frame an app thread waits on. Waiters `get()` a copy of the render's `std::shared_future`, so an exception thrown by the render reaches the first waiter, as it did with a plain `std::future`. On the worker thread (a completion or status callback), a frame whose render hasn't ended is queued behind the caller, so waiting on it, mapping it or rendering it again gets the ERROR below instead of a hang.

`RenderingSemaphore` coordinates the async render with array mapping/unmapping on the host side: a render waits for every mapped array to be unmapped, and mapping waits for a render in flight. It records which thread mapped each array and counts renders in queue order, so a thread holding a mapped array that asks to wait on a queued render (or on device work queued behind one), or the worker asking to wait on a frame, gets an ERROR instead of a hang: `anariGetProperty()` with `ANARI_WAIT` returns 0, `anariFrameReady()` with `ANARI_WAIT` returns 0, `anariMapFrame()` returns nullptr, and `anariRenderFrame()` doesn't queue a render while the frame's previous one waits. An `anariRelease()` that would privatize a shared array in that state privatizes it inline (once the worker is blocked on the maps) with a WARNING, since the queued render may still read the app's memory.

## Renderer Debug Modes

The `mode` parameter on the `default` renderer subtype selects a visualization:

- `default` — ambient + eye light shading
- `primitiveId`, `objectId`, `instanceId` — ID buffer visualization
- `Ng`, `Ng.abs` — geometric normals
- `uvw` — ray/barycentric coordinates
- `backface`, `hitSurface`, `hitVolume`, `opacityHeatmap`, `testFrame`
- `geometry.color`, `geometry.attribute0`–`3` — raw attribute inspection
- Embree raw IDs: `embreePrimID`, `embreeGeomID`, `embreeInstID`

## Attribute System

Geometries support per-vertex/per-primitive attributes (`color`, `attribute0`–`3`). At a ray hit, `Geometry::getAttributeValue(attr, ray)` interpolates using barycentric coordinates. `Material::colorAttribute()` specifies which attribute feeds the surface color.

## Adding a New Geometry Type

1. Create `geometry/MyGeom.h/.cpp` inheriting from `Geometry`
2. Override `commitParameters()` to read ANARI parameters and `finalize()` to build the Embree geometry
3. Add `MyGeom` to `Geometry::createInstance()` dispatch in `Geometry.cpp`
4. Register the new subtype in `HelideDefinitions.json`
5. Re-run `anari_generate_queries()` (handled automatically by CMake)

## Device-Level Parameters

Set on `ANARIDevice` before creating objects:

| Parameter | Type | Default | Effect |
|---|---|---|---|
| `allowInvalidMaterials` | bool | true | Render surfaces with no valid material in magenta |
| `invalidMaterialColor` | float4 | [1,0,1,1] | Color used for invalid-material surfaces |

## Key Files

- `HelideDevice.h/cpp` — device class + all object factory methods
- `HelideGlobalState.h/cpp` — per-device state (Embree device handle, tick counter)
- `renderer/Renderer.h/cpp` — core shading/ray marching logic
- `frame/Frame.h/cpp` — async frame scheduling and output channel management
- `HelideDefinitions.json` — extension/parameter declarations (input to code-gen)
