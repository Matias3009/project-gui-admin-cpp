// scene.hpp -- three colored rectangles that change color when clicked.
//
// The Scene knows nothing about windows or events: it only stores state,
// answers "what is at (x, y)?" and draws itself with an SDL_Renderer.
// main.cpp owns the window and the event loop and calls into the Scene.
#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>

// An RGB color, 0-255 per channel.
struct Rgb {
    Uint8 r, g, b;
};

// One rectangle on screen and the index of its current color in the palette.
struct ColorRect {
    SDL_FRect area;          // position and size, in pixels (floats in SDL3)
    std::size_t color = 0;   // index into Scene::palette
};

class Scene {
public:
    // the colors a rectangle cycles through: red, green, blue, then extras
    static constexpr std::array<Rgb, 7> palette{{
        {220, 40, 40},  {40, 180, 70}, {40, 90, 220},
        {240, 200, 40}, {160, 60, 200}, {40, 200, 200}, {240, 130, 40},
    }};

    // starts with a red, a green and a blue rectangle
    Scene();

    // (int width, int height)
    // places the three rectangles side by side for a window of that size;
    // call it again whenever the window is resized
    void layout(int width, int height);

    // (float x, float y)
    // handles a click: a rectangle under the point moves to its next color;
    // a click on the background rotates the colors of all three
    void click(float x, float y);

    // (SDL_Renderer* renderer)
    // clears the window to dark grey and draws the rectangles with an outline
    void draw(SDL_Renderer* renderer) const;

    // (float x, float y)
    // returns the index of the rectangle that contains the point, or -1
    int hit(float x, float y) const;

    // read-only access, used by the self test
    const std::array<ColorRect, 3>& rects() const { return rects_; }

private:
    // the three rectangles, left to right
    std::array<ColorRect, 3> rects_;
};
