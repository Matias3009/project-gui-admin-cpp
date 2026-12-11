// plugin_demo.cpp -- loads libmochi at RUN time with dlopen(), like a plugin.
//
// This program is NOT linked with libmochi (look at `ldd bin/demo-dlopen`:
// no libmochi there). It only includes mochi.h for the function TYPE.
//
//   dlopen(path, flags)   map the .so into this process, run its constructors
//   dlsym(handle, name)   address of an exported symbol, by its (C) name
//   dlerror()             text of the last error
//   dlclose(handle)       unload it when nobody uses it any more
//
// usage: demo-dlopen [path/to/libmochi.so] [mood 0-3]
#include <mochi/mochi.h>

#include <dlfcn.h>

#include <cstdio>
#include <cstdlib>

int main(int argc, char* argv[])
{
    const char* path = argc > 1 ? argv[1] : "./lib/libmochi.so";
    const int mood = argc > 2 ? std::atoi(argv[2]) : 3;

    // RTLD_NOW: resolve every symbol immediately (fail early, not mid-run).
    void* handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        std::fprintf(stderr, "dlopen failed: %s\n", dlerror());
        return 1;
    }

    // dlsym returns void*; we cast it to the real function pointer type.
    // A C++ name would have to be looked up MANGLED (_ZN5mochi...): that is
    // why plugins export extern "C" functions.
    auto draw = reinterpret_cast<mochi_draw_fn>(dlsym(handle, "mochi_draw"));
    auto version = reinterpret_cast<const char* (*)()>(dlsym(handle, "mochi_version"));
    if (!draw || !version) {
        std::fprintf(stderr, "dlsym failed: %s\n", dlerror());
        dlclose(handle);
        return 1;
    }

    std::printf("loaded %s (version %s) at run time\n", path, version());
    const int rc = draw(mood, 1);
    dlclose(handle);
    return rc == 0 ? 0 : 1;
}
