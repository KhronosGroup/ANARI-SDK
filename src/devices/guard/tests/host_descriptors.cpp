// Copyright 2026 The Khronos Group
// SPDX-License-Identifier: Apache-2.0

// The host keeps nothing the application left open across an exec: a pipe
// opened without O_CLOEXEC is not among the host's descriptors, while stdin,
// stdout, stderr and the two channels are.

#include "Recording.h"
#include "TestSupport.h"

#include <dirent.h>
#include <unistd.h>

#include <set>

using namespace guard_test;

// What each of the process's descriptors refers to, as /proc shows it
static std::set<std::string> openFiles(pid_t pid)
{
  std::set<std::string> files;
  const std::string dir = "/proc/" + std::to_string(pid) + "/fd";
  DIR *d = opendir(dir.c_str());
  CHECK(d);
  while (dirent *entry = readdir(d)) {
    if (entry->d_name[0] == '.')
      continue;
    char target[256] = {};
    const std::string path = dir + "/" + entry->d_name;
    if (readlink(path.c_str(), target, sizeof(target) - 1) > 0)
      files.insert(target);
  }
  closedir(d);
  return files;
}

int main()
{
  const std::string log = useRecordingDevice();

  int ends[2] = {-1, -1};
  CHECK(pipe(ends) == 0); // no O_CLOEXEC: inherited across exec
  char target[256] = {};
  const std::string self = "/proc/self/fd/" + std::to_string(ends[0]);
  CHECK(readlink(self.c_str(), target, sizeof(target) - 1) > 0);
  const std::string pipeName = target;

  ANARILibrary library = anariLoadLibrary("guard", nullptr, nullptr);
  CHECK(library);
  ANARIDevice d = anariNewDevice(library, "default");
  CHECK(d);
  // A round trip: the host is past its start.
  int32_t version = 0;
  anariGetProperty(
      d, d, "version", ANARI_INT32, &version, sizeof(version), ANARI_WAIT);

  const pid_t host = findChild(getpid(), "anariGuardHost");
  CHECK(host > 0);
  const std::set<std::string> files = openFiles(host);
  CHECK(files.count(pipeName) == 0);
  // The two channels are sockets.
  int sockets = 0;
  for (auto &f : files)
    sockets += f.rfind("socket:", 0) == 0;
  if (sockets != 2) {
    for (auto &f : files)
      std::fprintf(stderr, "host descriptor: %s\n", f.c_str());
  }
  CHECK(sockets == 2);

  anariRelease(d, d);
  anariUnloadLibrary(library);
  close(ends[0]);
  close(ends[1]);
  unlink(log.c_str());
  std::printf("passed\n");
  return 0;
}
