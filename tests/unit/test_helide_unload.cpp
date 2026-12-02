// Copyright 2026 The Khronos Group
// SPDX-License-Identifier: Apache-2.0

// Regression for helide unloaded just after rendering. helide's renders run on
// TBB's worker threads when helide is built against an Embree with TBB, and
// when the last user of TBB lets go TBB shuts its workers down without waiting
// for them: one still running once the application had unloaded helide, and
// TBB with it, could crash the process. helide now waits for them as its
// device goes (anari_embree::TaskingLifetime), so no thread it started is left
// once it is unloaded.

#include "catch.hpp"
#include "helide_render_test.h"

#if defined(__linux__)
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <string>
#endif

using namespace helide_test;

namespace {

#if defined(__linux__)
// The number of this process's threads that have not begun to end: a thread
// that has ended, even one already joined, may still be listed for a moment
// while the kernel finishes with it, but is marked as exiting (PF_EXITING in
// the flags, the 9th field of its stat) before anything joining it returns.
int runningThreadCount()
{
  constexpr unsigned long PF_EXITING = 0x4;
  int count = 0;
  if (DIR *tasks = opendir("/proc/self/task")) {
    while (dirent *entry = readdir(tasks)) {
      if (entry->d_name[0] == '.')
        continue;
      std::ifstream statFile(
          std::string("/proc/self/task/") + entry->d_name + "/stat");
      std::string stat;
      std::getline(statFile, stat);
      // "tid (comm) state ppid ..."; comm may itself contain parentheses
      const size_t close = stat.rfind(')');
      if (close == std::string::npos)
        continue;
      std::istringstream fields(stat.substr(close + 1));
      std::string field;
      for (int i = 3; i <= 9 && fields >> field; i++) {
        if (i == 9)
          count += (std::stoul(field) & PF_EXITING) == 0;
      }
    }
    closedir(tasks);
  }
  return count;
}
#endif

} // namespace

SCENARIO("helide leaves no thread behind once unloaded", "[helide_unload]")
{
  // Each round loads helide, renders one frame large enough for many of TBB's
  // workers to take part, and releases and unloads helide at once.
  for (int i = 0; i < 10; i++) {
#if defined(__linux__)
    const int threadsBefore = runningThreadCount();
#endif
    StatusLog log;
    anari::Library lib = anari::loadLibrary("helide", collectStatus, &log);
    if (lib == nullptr) {
      WARN("helide library not available; skipping unload test");
      return;
    }
    anari::Device d = anari::newDevice(lib, "default");
    auto scene = makeTriangleWorld(d, kCenterTriangle);
    auto frame = newFrame(d, scene.world);
    anari::setParameter(d, frame, "size", uint2(1024, 1024));
    anari::commitParameters(d, frame);
    anari::render(d, frame);
    anari::wait(d, frame);
    anari::release(d, frame);
    anari::release(d, scene.world);
    anari::release(d, scene.surface);
    anari::release(d, scene.positions);
    anari::release(d, d);
    anari::unloadLibrary(lib);

    CHECK(log.errors.messages == std::vector<std::string>{});
#if defined(__linux__)
    CHECK(runningThreadCount() == threadsBefore);
#endif
  }
}
