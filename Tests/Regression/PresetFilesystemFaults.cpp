// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Linux link-time test wrappers, scoped to this suite's private fixture names.
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <cstdio>

extern "C" int __real_link(const char* from, const char* to) noexcept;
extern "C" int __real_unlink(const char* path) noexcept;
extern "C" int __real_remove(const char* path) noexcept;
extern "C" ssize_t __real_write(int fd, const void* data, size_t bytes);

namespace {
bool fixture(const char* path) { return path != nullptr && std::strstr(path, "/swara-fault-") != nullptr; }
bool cleanupFault(const char* path) {
    return fixture(path) && std::getenv("SWARA_TEST_NO_UNLINK") != nullptr
        && std::strlen(path) >= 4 && std::strcmp(path + std::strlen(path) - 4, ".tmp") == 0;
}
}
extern "C" int __wrap_link(const char* from, const char* to) noexcept {
    if (fixture(to) && std::getenv("SWARA_TEST_NO_LINK") != nullptr) { errno = EOPNOTSUPP; return -1; }
    return __real_link(from, to);
}
extern "C" int __wrap_unlink(const char* path) noexcept {
    if (cleanupFault(path)) { errno=EACCES; return -1; }
    return __real_unlink(path);
}
extern "C" int __wrap_remove(const char* path) noexcept {
    if (cleanupFault(path)) { errno=EACCES; return -1; }
    return __real_remove(path);
}

extern "C" ssize_t __wrap_write(int fd, const void* data, size_t bytes) {
    if (std::getenv("SWARA_TEST_SHORT_WRITE") != nullptr && bytes > 1) {
        char descriptor[64], path[4096];
        std::snprintf(descriptor,sizeof(descriptor),"/proc/self/fd/%d",fd);
        const auto size = readlink(descriptor,path,sizeof(path)-1);
        if (size > 0) {
            path[size] = 0;
            if (fixture(path) && std::strstr(path,".tmp") != nullptr)
                return __real_write(fd, data, bytes / 2);
        }
    }
    return __real_write(fd, data, bytes);
}
