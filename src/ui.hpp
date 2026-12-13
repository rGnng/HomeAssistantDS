#pragma once
#include "home.hpp"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <map>

class UI {
public:
    explicit UI(Home& home, bool light);
    ~UI();
    bool update();
    void top(SDL_Renderer* renderer, const char* time);
    void bottom(SDL_Renderer* renderer);
    bool key(SDL_Keycode key);
    bool pointer(int x, int y, bool down);
    void cancel();

private:
    Home& home;
    Snapshot data;
    int tab = 0, pressed = -1;
    std::array<int, Count> cursor{};
    std::optional<Entity> armed, touched;
    const Entity* selected() const;
    int pages() const;
    void page(int direction);
    void activate();
    int hit(int x, int y) const;

    using Color = Uint32;
    Color bg, paper, ink, dim, line, accent, tint;
    std::map<int, std::pair<TTF_Font*, TTF_Font*>> fonts;
    SDL_Renderer* r = nullptr;
    void box(int x, int y, int w, int h, int radius, Color color);
    void stroke(int x, int y, int x2, int y2, int width, Color color);
    void text(std::string value, int x, int y, int width, int size, Color color, int align = 0);
    void icon(int group, int x, int y, Color color);
};
