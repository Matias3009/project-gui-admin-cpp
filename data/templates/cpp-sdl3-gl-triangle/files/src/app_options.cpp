// app_options.cpp -- option parsing and framebuffer capture.
#include "app_options.hpp"

#include "gl_loader.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

bool parse_options(int argc, char** argv, AppOptions& out)
{
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool has_value = i + 1 < argc;
        if (std::strcmp(a, "--frames") == 0 && has_value) {
            out.frames = std::atoi(argv[++i]);
        } else if (std::strcmp(a, "--shot") == 0 && has_value) {
            out.shot = argv[++i];
        } else if (std::strcmp(a, "--time") == 0 && has_value) {
            out.fixed_time = static_cast<float>(std::atof(argv[++i]));
        } else {
            std::printf("usage: %s [--frames N] [--shot out.bmp] [--time SECONDS]\n"
                        "  --frames N     quit after N frames\n"
                        "  --shot FILE    save the last frame as a BMP image\n"
                        "  --time S       freeze the animation at S seconds\n",
                        argv[0]);
            return false;
        }
    }
    if (!out.shot.empty() && out.frames == 0)
        out.frames = 3;   // a screenshot implies a short run
    return true;
}

bool save_framebuffer_bmp(const std::string& path, int width, int height)
{
    const std::size_t row = static_cast<std::size_t>(width) * 4;
    std::vector<unsigned char> pixels(row * static_cast<std::size_t>(height));
    gl::ReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    // OpenGL's first row is the BOTTOM of the image; files start at the top.
    std::vector<unsigned char> flipped(pixels.size());
    for (int y = 0; y < height; ++y)
        std::memcpy(&flipped[static_cast<std::size_t>(y) * row],
                    &pixels[static_cast<std::size_t>(height - 1 - y) * row], row);

    SDL_Surface* s = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_ABGR8888,
                                           flipped.data(), static_cast<int>(row));
    if (!s)
        return false;
    const bool ok = SDL_SaveBMP(s, path.c_str());
    SDL_DestroySurface(s);
    if (ok)
        SDL_Log("saved %s", path.c_str());
    return ok;
}
