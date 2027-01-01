// Host only. Inject EIO after three real 64-byte worker reads.
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" FILE* __real_fopen(const char*, const char*);

namespace {
size_t remaining = 192;
ssize_t read_chunk(void* source, char* dst, size_t n) {
  if (!remaining) {
    std::fprintf(stderr, "GPX injected EIO\n");
    errno = EIO;
    return -1;
  }
  if (n > remaining) n = remaining;
  assert(std::fread(dst, 1, n, static_cast<FILE*>(source)) == n);
  remaining -= n;
  return n;
}
int close_source(void* source) {
  assert(!remaining);
  const int rc = std::fclose(static_cast<FILE*>(source));
  assert(!rc);
  std::fprintf(stderr, "GPX reader closed\n");
  return rc;
}
}

extern "C" FILE* __wrap_fopen(const char* path, const char* mode) {
  const auto list = std::getenv("TRIP_LIST");
  if (list && (!std::strcmp(list, "denied") || !std::strcmp(list, "disk")) &&
      std::strstr(path, "/logs/gnss_") && !std::strcmp(mode, "rb")) {
    static bool failed = false;
    if (!failed) {
      failed = true;
      errno = !std::strcmp(list, "denied") ? EACCES : EIO;
      return nullptr;
    }
  }
  // Simulate three successive card contents at the same read-only path.
  if (std::getenv("BENCH_COPY") && !std::strcmp(path, MOTOLINK_STORAGE_MOUNT_PATH "/DEMO.GPX")) {
    static unsigned opens = 0;
    assert(!std::strcmp(mode, "rb") && opens < 3);
    ++opens;
    if (opens == 2) path = std::getenv("BENCH_ORIGINAL");
    if (opens == 3) path = std::getenv("BENCH_COPY");
  }
  if (std::getenv("GPX_RESOURCES") && !std::strcmp(path, MOTOLINK_STORAGE_MOUNT_PATH "/DEMO.GPX")) {
    static unsigned opens = 0;
    const int faults[] = {0, ENOMEM, ENFILE, EMFILE, 0};
    assert(!std::strcmp(mode, "rb") && opens < 5);
    const int fault = faults[opens++];
    if (fault) {
      errno = fault;
      return nullptr;
    }
    return __real_fopen(path, mode);
  }
  FILE* source = __real_fopen(path, mode);
  static unsigned attempt = 0;
  const auto moving = std::getenv("GPX_MOVING");
  const bool first = moving && !std::strcmp(moving, "load");
  if ((first || std::getenv("GPX_FAULT")) && !std::strcmp(path, MOTOLINK_STORAGE_MOUNT_PATH "/DEMO.GPX")
      && ++attempt == (first ? 1u : 2u)) {
    assert(source && !std::strcmp(mode, "rb"));
    cookie_io_functions_t ops{};
    ops.read = read_chunk;
    ops.close = close_source;
    FILE* stream = fopencookie(source, "r", ops);
    assert(stream);
    return stream;
  }
  return source;
}
