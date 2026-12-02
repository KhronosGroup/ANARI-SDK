// Copyright 2021-2026 The Khronos Group
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "RenderingSemaphore.h"
#include "HelideMath.h"
// helium
#include "helium/BaseGlobalDeviceState.h"
#include "helium/TaskQueue.h"
// embree
#include <anari_embree/tasking.h>
#include <embree4/rtcore.h>

namespace helide {

struct Frame;

struct HelideGlobalState : public helium::BaseGlobalDeviceState
{
  // Ahead of taskQueue, so destroyed after it: once the device has released
  // its Embree device and the queue's thread, which runs TBB work, has ended,
  // this waits for TBB's worker threads, so that none outlives the library.
  anari_embree::TaskingLifetime tasking;

  int numThreads{1};

  struct ObjectUpdates
  {
    helium::TimeStamp lastBLSReconstructSceneRequest{0};
    helium::TimeStamp lastBLSCommitSceneRequest{0};
    helium::TimeStamp lastTLSReconstructSceneRequest{0};
  } objectUpdates;

  helium::tasking::TaskQueue taskQueue{64};
  RenderingSemaphore renderingSemaphore;

  anari::Device anariDevice{nullptr}; // public handle of _this_ helide instance
  RTCDevice embreeDevice{nullptr};

  bool allowInvalidSurfaceMaterials{true};
  float4 invalidMaterialColor{1.f, 0.f, 1.f, 1.f};

  // Helper methods //

  HelideGlobalState(ANARIDevice d);
};

// Helper functions/macros ////////////////////////////////////////////////////

inline HelideGlobalState *asHelideState(helium::BaseGlobalDeviceState *s)
{
  return (HelideGlobalState *)s;
}

#define HELIDE_ANARI_TYPEFOR_SPECIALIZATION(type, anari_type)                  \
  namespace anari {                                                            \
  ANARI_TYPEFOR_SPECIALIZATION(type, anari_type);                              \
  }

#define HELIDE_ANARI_TYPEFOR_DEFINITION(type)                                  \
  namespace anari {                                                            \
  ANARI_TYPEFOR_DEFINITION(type);                                              \
  }

} // namespace helide
