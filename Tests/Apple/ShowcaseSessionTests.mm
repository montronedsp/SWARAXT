// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#import <Foundation/Foundation.h>

#include <dlfcn.h>
#include <cstdio>

int main(int argc, char** argv)
{
    @autoreleasepool {
        if (argc != 3 || [NSObject class] == Nil)
            return 2;
        const auto claim = [](const char* path, bool expected) {
            void* handle = dlopen(path, RTLD_LOCAL | RTLD_NOW);
            if (handle == nullptr)
            {
                std::fprintf(stderr, "%s\n", dlerror());
                return false;
            }
            const auto marker = reinterpret_cast<bool (*)()>(dlsym(handle, "swaraxtClaimShowcase"));
            const bool result = marker != nullptr && marker() == expected;
            if (dlclose(handle) != 0)
                return false;
            void* loaded = dlopen(path, RTLD_NOLOAD | RTLD_NOW);
            if (loaded != nullptr)
            {
                dlclose(loaded);
                std::fprintf(stderr, "Probe remained resident after dlclose\n");
                return false;
            }
            return result;
        };
        if (!claim(argv[1], true) || !claim(argv[2], false) || !claim(argv[1], false))
            return 1;
        std::puts("Showcase claim survives actual module unload and is shared by independent modules");
        return 0;
    }
}
