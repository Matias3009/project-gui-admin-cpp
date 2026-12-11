// main.cpp -- window, renderer and event loop for the rectangles demo.
//
// The life of an SDL program:
//   1. SDL_Init(SDL_INIT_VIDEO)         start the video subsystem
//   2. SDL_CreateWindowAndRenderer()    a window plus a 2D GPU renderer
//   3. loop: poll events -> update state -> draw -> SDL_RenderPresent()
//   4. destroy what was created, SDL_Quit()
//
// Usage:  sdl3-rects              interactive
//         sdl3-rects --selftest   checks the click logic without a window
#include "scene.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>   // lets SDL provide main() on every platform

#include <cstdio>
#include <cstring>

// (void)
// checks Scene::click on the three rectangles and on the background,
// returns 0 when everything behaves as expected
static int selftest()
{
    Scene s;
    s.layout(800, 450);
    const auto center = [&](int i) {
        const SDL_FRect& a = s.rects()[static_cast<std::size_t>(i)].area;
        return SDL_FPoint{a.x + a.w / 2, a.y + a.h / 2};
    };
    bool ok = true;
    for (int i = 0; i < 3; ++i) {
        const SDL_FPoint p = center(i);
        ok = ok && s.hit(p.x, p.y) == i;
        s.click(p.x, p.y);
        ok = ok && s.rects()[static_cast<std::size_t>(i)].color ==
                       static_cast<std::size_t>(i) + 1;
    }
    s.click(1, 1);                                  // background
    ok = ok && s.rects()[0].color == 2 && s.rects()[2].color == 4;
    std::puts(ok ? "selftest: OK" : "selftest: FAILED");
    return ok ? 0 : 1;
}

int main(int argc, char* argv[])
{
    if (argc > 1 && std::strcmp(argv[1], "--selftest") == 0)
        return selftest();

    if (!SDL_Init(SDL_INIT_VIDEO)) {               // SDL3 returns bool
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("SDL3 rectangles - click them", 800, 450,
                                     SDL_WINDOW_RESIZABLE, &window, &renderer)) {
        SDL_Log("window/renderer failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);               // wait for the screen refresh

    Scene scene;
    int w = 0, h = 0;
    SDL_GetWindowSize(window, &w, &h);
    scene.layout(w, h);

    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {                // drain every pending event
            switch (e.type) {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (e.key.key == SDLK_ESCAPE)
                    running = false;
                break;
            case SDL_EVENT_WINDOW_RESIZED:
                scene.layout(e.window.data1, e.window.data2);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (e.button.button == SDL_BUTTON_LEFT)
                    scene.click(e.button.x, e.button.y);
                break;
            default:
                break;
            }
        }
        scene.draw(renderer);
        SDL_RenderPresent(renderer);               // show the finished frame
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
