/* mochi.h -- C interface of libmochi.
 *
 * Why a C interface in a C++ library?
 *   - C has no name mangling: the symbol for mochi_draw is literally
 *     "mochi_draw", so dlsym(handle, "mochi_draw") finds it.
 *   - The C ABI is stable and every language can call it (C, Python ctypes,
 *     Rust, Go cgo...). C++ ABIs (classes, std::string) are not portable.
 * `extern "C"` tells the C++ compiler to use C linkage for these names.
 */
#ifndef MOCHI_H
#define MOCHI_H

#ifndef MOCHI_C_API
#define MOCHI_C_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* (int mood, int use_color)
 * prints Mochi to standard output. mood: 0 happy, 1 sleepy, 2 surprised,
 * 3 love. Returns 0 on success, -1 for an unknown mood. */
MOCHI_C_API int mochi_draw(int mood, int use_color);

/* version string of the loaded library, e.g. "1.0.0" */
MOCHI_C_API const char* mochi_version(void);

/* the type of mochi_draw, handy for dlsym() casts */
typedef int (*mochi_draw_fn)(int, int);

#ifdef __cplusplus
}
#endif

#endif /* MOCHI_H */
