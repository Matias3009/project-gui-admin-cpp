// scene.cpp -- Scene implementation.
#include "scene.hpp"

Scene::Scene()
{
    for (std::size_t i = 0; i < rects_.size(); ++i)
        rects_[i].color = i;          // 0 = red, 1 = green, 2 = blue
    layout(800, 450);
}

void Scene::layout(int width, int height)
{
    // 3 rectangles and 4 gaps across the width; each gap is 1/4 of a rect.
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float rect_w = w / (3.0f + 4.0f * 0.25f);
    const float gap = rect_w * 0.25f;
    const float rect_h = h * 0.6f;
    for (std::size_t i = 0; i < rects_.size(); ++i) {
        rects_[i].area = SDL_FRect{gap + static_cast<float>(i) * (rect_w + gap),
                                   (h - rect_h) / 2.0f, rect_w, rect_h};
    }
}

int Scene::hit(float x, float y) const
{
    const SDL_FPoint p{x, y};
    for (std::size_t i = 0; i < rects_.size(); ++i)
        if (SDL_PointInRectFloat(&p, &rects_[i].area))
            return static_cast<int>(i);
    return -1;
}

void Scene::click(float x, float y)
{
    if (int i = hit(x, y); i >= 0) {
        auto& r = rects_[static_cast<std::size_t>(i)];
        r.color = (r.color + 1) % palette.size();
    } else {
        for (auto& r : rects_)
            r.color = (r.color + 1) % palette.size();
    }
}

void Scene::draw(SDL_Renderer* renderer) const
{
    SDL_SetRenderDrawColor(renderer, 30, 30, 36, 255);
    SDL_RenderClear(renderer);
    for (const auto& r : rects_) {
        const Rgb c = palette[r.color];
        SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, 255);
        SDL_RenderFillRect(renderer, &r.area);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderRect(renderer, &r.area);
    }
}
