// Copyright 2026 The Khronos Group
// SPDX-License-Identifier: Apache-2.0

#pragma once

// The lifetime of the tasking system's threads, tied to a device's.
//
// TBB's worker threads belong to the process, not to the device that set them
// going, and when the last user of TBB lets go TBB shuts them down without
// waiting for them. A worker that has yet to finish starting then reads what
// TBB has already freed, and the process crashes: typically just after an
// application releases its last device and unloads the device's library.
//
// A TaskingLifetime made with the device waits instead, when it is
// destroyed, for TBB's workers to end, if nothing else in the process still
// uses TBB. Destroy it after the device has released its Embree device and
// after every thread of the device's own that has run TBB work has ended:
// TBB counts such a thread as a user until it ends. With Embree's internal
// tasking system, or a TBB without task_scheduler_handle (before oneTBB
// 2021.6), it does nothing.

#ifdef ANARI_EMBREE_TBB
#include <tbb/version.h>
#if TBB_INTERFACE_VERSION >= 12060
#include <tbb/global_control.h>
#define ANARI_EMBREE_TBB_FINALIZE
#endif
#endif

#include <new>

namespace anari_embree {

class TaskingLifetime
{
 public:
  TaskingLifetime() = default;
  TaskingLifetime(const TaskingLifetime &) = delete;
  TaskingLifetime &operator=(const TaskingLifetime &) = delete;

#ifdef ANARI_EMBREE_TBB_FINALIZE
  ~TaskingLifetime()
  {
    // False, and no waiting, when another user of TBB remains: TBB's threads
    // then stay up, and there is nothing to wait for.
    tbb::finalize(m_handle, std::nothrow);
  }

 private:
  tbb::task_scheduler_handle m_handle{tbb::attach{}};
#endif
};

} // namespace anari_embree
