// Copyright 2026 The Khronos Group
// SPDX-License-Identifier: Apache-2.0

// halcyon unloaded just after rendering leaves no thread behind. Its renders
// run on TBB's worker threads when it is built against an Embree with TBB, and
// when the last user of TBB lets go TBB shuts its workers down without waiting
// for them: one still running once the application had unloaded halcyon, and
// TBB with it, could crash the process. halcyon waits for them as its device
// goes (anari_embree::TaskingLifetime).

// anari
#define ANARI_LINALG_DEFINITIONS
#include <anari/anari_cpp/ext/linalg.h>
#include <anari/anari_cpp.hpp>
// std
#include <cstdio>
#include <string>
#if defined(__linux__)
#include <dirent.h>
#include <fstream>
#include <sstream>
#endif

namespace {

using namespace anari::math;

int g_errors = 0;

void statusFunc(const void *,
    ANARIDevice,
    ANARIObject,
    ANARIDataType,
    ANARIStatusSeverity severity,
    ANARIStatusCode,
    const char *message)
{
  if (severity <= ANARI_SEVERITY_ERROR) {
    std::fprintf(stderr, "[ERROR] %s\n", message);
    g_errors++;
  }
}

// The number of this process's threads that have not begun to end: a thread
// that has ended, even one already joined, may still be listed for a moment
// while the kernel finishes with it, but is marked as exiting (PF_EXITING in
// the flags, the 9th field of its stat) before anything joining it returns.
// -1 where there is no /proc to count them in.
int runningThreadCount()
{
#if defined(__linux__)
  constexpr unsigned long PF_EXITING = 0x4;
  int count = 0;
  DIR *tasks = opendir("/proc/self/task");
  if (!tasks)
    return -1;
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
  return count;
#else
  return -1;
#endif
}

// Loads halcyon, renders one frame large enough for many of TBB's workers to
// take part, and releases and unloads halcyon at once
bool renderAndUnload()
{
  auto library = anari::loadLibrary("halcyon", statusFunc);
  if (!library) {
    std::fprintf(stderr, "failed to load halcyon library\n");
    return false;
  }
  auto d = anari::newDevice(library, "default");

  const float3 vertices[3] = {
      {-0.5f, -0.5f, 0.f}, {0.5f, -0.5f, 0.f}, {0.f, 0.5f, 0.f}};
  auto geometry = anari::newObject<anari::Geometry>(d, "triangle");
  anari::setParameterArray1D(d, geometry, "vertex.position", vertices, 3);
  anari::commitParameters(d, geometry);
  auto material = anari::newObject<anari::Material>(d, "matte");
  anari::commitParameters(d, material);
  auto surface = anari::newObject<anari::Surface>(d);
  anari::setAndReleaseParameter(d, surface, "geometry", geometry);
  anari::setAndReleaseParameter(d, surface, "material", material);
  anari::commitParameters(d, surface);
  auto world = anari::newObject<anari::World>(d);
  anari::setParameterArray1D(d, world, "surface", &surface, 1);
  anari::release(d, surface);
  anari::commitParameters(d, world);

  auto camera = anari::newObject<anari::Camera>(d, "perspective");
  anari::setParameter(d, camera, "position", float3(0.f, 0.f, 2.f));
  anari::setParameter(d, camera, "direction", float3(0.f, 0.f, -1.f));
  anari::commitParameters(d, camera);
  auto renderer = anari::newObject<anari::Renderer>(d, "preview");
  anari::commitParameters(d, renderer);

  auto frame = anari::newObject<anari::Frame>(d);
  anari::setParameter(d, frame, "size", uint2(1024, 1024));
  anari::setParameter(d, frame, "channel.color", ANARI_FLOAT32_VEC4);
  anari::setAndReleaseParameter(d, frame, "world", world);
  anari::setAndReleaseParameter(d, frame, "camera", camera);
  anari::setAndReleaseParameter(d, frame, "renderer", renderer);
  anari::commitParameters(d, frame);
  anari::render(d, frame);
  anari::wait(d, frame);
  anari::release(d, frame);

  anari::release(d, d);
  anari::unloadLibrary(library);
  return true;
}

} // namespace

int main()
{
  bool pass = true;
  for (int i = 0; i < 10; i++) {
    const int before = runningThreadCount();
    if (!renderAndUnload())
      return 1;
    const int after = runningThreadCount();
    if (after != before) {
      std::fprintf(stderr,
          "FAIL: round %d: %d threads before loading halcyon, %d after "
          "unloading it\n",
          i,
          before,
          after);
      pass = false;
    }
  }
  if (g_errors != 0) {
    std::fprintf(stderr, "FAIL: %d error messages\n", g_errors);
    pass = false;
  }
  if (pass)
    std::printf("PASS: no thread left once halcyon is unloaded\n");
  return pass ? 0 : 1;
}
