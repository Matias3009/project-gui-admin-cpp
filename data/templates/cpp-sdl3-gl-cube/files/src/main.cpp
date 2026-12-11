// main.cpp -- SDL3 window + OpenGL 3.3 core context + render loop.
//
// Same structure as the triangle project; the differences are a depth
// buffer (SDL_GL_DEPTH_SIZE + GL_DEPTH_TEST) and the Cube instead of the
// Triangle. Read src/cube.cpp for the 3D part and src/corner_quad.cpp for
// the shader tutorial.
//
// SDL creates the window and the OpenGL context; after that, every drawing
// call is plain OpenGL (through the gl:: pointers of gl_loader.hpp).
//
//   sdl3-gl-cube                         interactive (Esc quits)
//   sdl3-gl-cube --shot out.bmp --time 0.25   render and save a frame
#include "app_options.hpp"
#include "corner_quad.hpp"
#include "gl_loader.hpp"
#include "cube.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

int main(int argc, char* argv[])
{
    AppOptions opt;
    if (!parse_options(argc, argv, opt))
        return 0;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    // Ask for OpenGL 3.3 "core profile" (modern OpenGL, no fixed pipeline).
    // These attributes must be set BEFORE the window is created.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);   // we need a depth buffer in 3D

    SDL_Window* window = SDL_CreateWindow("SDL3 + OpenGL: rotating cube",
                                          800, 600,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context || !gl::load()) {
        SDL_Log("OpenGL 3.3 is not available: %s", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);   // vsync
    SDL_Log("OpenGL %s", reinterpret_cast<const char*>(gl::GetString(GL_VERSION)));

    int status = 0;
    {   // scope: GL objects must be destroyed while the context still exists
        Cube cube;
        CornerQuad corner;
        if (!cube.ok() || !corner.ok()) {
            status = 1;
        } else {
            const Uint64 start = SDL_GetTicks();
            bool running = true;
            for (int frame = 0; running; ++frame) {
                SDL_Event e;
                while (SDL_PollEvent(&e)) {
                    if (e.type == SDL_EVENT_QUIT ||
                        (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE))
                        running = false;
                }

                int w = 0, h = 0;
                SDL_GetWindowSizeInPixels(window, &w, &h);
                const float t = opt.fixed_time >= 0.0f
                                    ? opt.fixed_time
                                    : static_cast<float>(SDL_GetTicks() - start) / 1000.0f;

                gl::Viewport(0, 0, w, h);
                gl::ClearColor(0.08f, 0.08f, 0.10f, 1.0f);
                gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                gl::Enable(GL_DEPTH_TEST);     // nearest face wins

                cube.draw(t, static_cast<float>(w) / static_cast<float>(h ? h : 1));
                gl::Disable(GL_DEPTH_TEST);    // the 2D overlay is always on top
                corner.draw(w, h, t);

                const bool last = opt.frames > 0 && frame + 1 >= opt.frames;
                if (last && !opt.shot.empty())
                    save_framebuffer_bmp(opt.shot, w, h);   // before the swap
                SDL_GL_SwapWindow(window);
                if (last)
                    running = false;
            }
        }
    }

    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return status;
}
