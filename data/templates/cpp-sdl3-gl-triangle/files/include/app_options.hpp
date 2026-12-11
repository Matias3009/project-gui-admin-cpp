// app_options.hpp -- command line options and the screenshot helper.
#pragma once

#include <string>

// What the user asked for on the command line.
struct AppOptions {
    // stop after this many frames (0 = run until the window is closed)
    int frames = 0;
    // if not empty, save the last frame to this .bmp file before exiting
    std::string shot;
    // if >= 0, freeze the animation clock at this many seconds
    float fixed_time = -1.0f;
};

// (int argc, char** argv, AppOptions& out)
// reads --frames N, --shot FILE.bmp, --time SECONDS and --help;
// returns false when the program should exit (help shown or bad option)
bool parse_options(int argc, char** argv, AppOptions& out);

// (const std::string& path, int width, int height)
// reads the current OpenGL framebuffer and writes it as a BMP file;
// returns false on error
bool save_framebuffer_bmp(const std::string& path, int width, int height);
