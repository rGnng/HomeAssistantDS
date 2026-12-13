#pragma once
#include "dashboard.hpp"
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
    Dashboard board;
    bool demo = false, automatic = false;
    enum View { Main, Edit, Picker, AC } view = Main;
    int page = 0, focus = 0, slot = 0, group = 0, choice = 0, setting = 0, pressed = -1;
    std::vector<int> readings, controls;
    std::vector<Entity> options;
    std::string draft, error;
    std::optional<Entity> armed, touched;
    void layout();
    const Slot& entry(int i) const;
    const Entity* get(int i) const;
    std::string name(int i) const;
    void changePage(int delta);
    void pick(int delta);
    void save(Slot replacement);
    void adjust(int delta);
    void action(int id);
    int hit(int x, int y) const;
    void editor();
    void climate();
    void remote();

    using Color = Uint32;
    Color bg, paper, ink, dim, line, accent, tint;
    struct Faces { TTF_Font *main = nullptr, *kana = nullptr, *han = nullptr; };
    std::map<int,Faces> fonts;
    SDL_Renderer* r = nullptr;
    void box(int x, int y, int w, int h, int radius, Color color);
    void stroke(int x, int y, int x2, int y2, int width, Color color);
    void text(std::string value, int x, int y, int width, int size, Color color, int align = 0);
    void icon(int kind, int x, int y, Color color, Color fill);
    void button(int id, int x, int y, int w, std::string title, bool active = false);
};
