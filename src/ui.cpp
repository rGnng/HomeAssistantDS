#include "ui.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>

namespace {
constexpr int rows = 6, rowHeight = 91, first = 110, footer = first + rows*rowHeight;
constexpr int apps = 4, prev = 5, next = 6, action = 7, row = 10, control = 20;
SDL_Color rgb(Uint32 v) { return {Uint8(v >> 16), Uint8(v >> 8), Uint8(v), 255}; }
std::string value(const Entity& e)
{
    if (e.state == "unavailable") return "Unavailable";
    if (e.id.starts_with("scene.")) return "Run";
    if (e.state == "unknown") return "Unknown";
    if (e.state == "on") return "On";
    if (e.state == "off") return "Off";
    return e.state + (e.unit.empty() ? "" : " " + e.unit);
}
}

UI::UI(Home& home, bool light) : home(home)
{
    bg = light ? 0xeeefea : 0x12171a;
    paper = light ? 0xffffff : 0x20272c;
    ink = light ? 0x14232b : 0xf2f4ee;
    dim = light ? 0x59666b : 0xabb7bb;
    line = light ? 0xd2d9d6 : 0x394347;
    accent = light ? 0x007460 : 0x86e3c4;
    tint = light ? 0xd5eee6 : 0x1a403c;
}
UI::~UI()
{
    for (auto& [size, pair] : fonts) {
        TTF_CloseFont(pair.first);
        TTF_CloseFont(pair.second);
    }
}

void UI::box(int x, int y, int w, int h, int radius, Color color)
{
    auto c = rgb(color);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    SDL_FRect rect{float(x), float(y+radius), float(w), float(h-2*radius)};
    if (rect.h > 0) SDL_RenderFillRect(r, &rect);
    for (int i = 0; i < radius; ++i) {
        int d = radius - int(std::round(std::sqrt(radius*radius - std::pow(radius-i-.5, 2))));
        SDL_RenderLine(r, x+d, y+i, x+w-d-1, y+i);
        SDL_RenderLine(r, x+d, y+h-i-1, x+w-d-1, y+h-i-1);
    }
}
void UI::stroke(int x, int y, int x2, int y2, int width, Color color)
{
    int steps = std::max(std::abs(x2-x), std::abs(y2-y));
    for (int i = 0; i <= steps; ++i)
        box(x+(x2-x)*i/steps-width/2, y+(y2-y)*i/steps-width/2, width, width, width/2, color);
}
void UI::text(std::string s, int x, int y, int width, int size, Color color, int align)
{
    if (s.empty()) return;
    auto& [font, fallback] = fonts[size];
    if (!font) {
        auto dir = std::filesystem::path(SDL_GetBasePath()) / "fonts";
        font = TTF_OpenFont((dir / (size >= 32 ? "SpaceGrotesk-Bold.ttf" : "SpaceGrotesk-Medium.ttf")).c_str(), size);
        fallback = TTF_OpenFont((dir / "MPLUS1p-Regular.ttf").c_str(), size);
        if (!font || !fallback) throw std::runtime_error("Cannot load fonts");
        TTF_AddFallbackFont(font, fallback);
    }
    int full = 0;
    TTF_GetStringSize(font, s.c_str(), 0, &full, nullptr);
    if (full > width) {
        size_t length = 0;
        TTF_MeasureString(font, s.c_str(), 0, width-size, nullptr, &length);
        s = s.substr(0, length) + "…";
    }
    auto* image = TTF_RenderText_Blended(font, s.c_str(), 0, rgb(color));
    if (!image) return;
    auto* texture = SDL_CreateTextureFromSurface(r, image);
    float left = x + (align == 1 ? (width-image->w)*.5f : align == 2 ? width-image->w : 0);
    SDL_FRect dest{std::round(left), float(y-image->h/2), float(image->w), float(image->h)};
    SDL_RenderTexture(r, texture, nullptr, &dest);
    SDL_DestroyTexture(texture);
    SDL_DestroySurface(image);
}

void UI::icon(int group, int x, int y, Color color)
{
    auto draw = [&](int a, int b, int u, int v){ stroke(x+a, y+b, x+u, y+v, 12, color); };
    auto ring = [&](int radius) {
        box(x-radius,y-radius,2*radius,2*radius,radius,color);
        box(x-radius+12,y-radius+12,2*radius-24,2*radius-24,radius-12,tint);
    };
    if (group == Lights) {
        ring(58);
        box(x-24,y+38,48,30,6,color);
        box(x-19,y+76,38,11,5,color);
        for (int i = -3; i <= 3; ++i) {
            double a = i * .55;
            draw(82*std::sin(a), -82*std::cos(a), 99*std::sin(a), -99*std::cos(a));
        }
    } else if (group == Switches) {
        ring(80);
        box(x-29,y-97,58,60,0,tint);
        draw(0,-92,0,-5);
    } else if (group == Scenes) {
        draw(0,-90,26,-26); draw(26,-26,90,0);
        draw(90,0,26,26); draw(26,26,0,90);
        draw(0,90,-26,26); draw(-26,26,-90,0);
        draw(-90,0,-26,-26); draw(-26,-26,0,-90);
    } else {
        draw(-102,0,-60,0); draw(-60,0,-27,-75); draw(-27,-75,15,75);
        draw(15,75,54,0); draw(54,0,102,0);
    }
}
const Entity* UI::selected() const
{
    return data.groups[tab].empty() ? nullptr : &data.groups[tab][cursor[tab]];
}
int UI::pages() const { return std::max(1, (int(data.groups[tab].size()) + rows-1)/rows); }
void UI::page(int direction)
{
    if (pages() <= 1) return;
    cursor[tab] = ((cursor[tab]/rows + pages() + direction) % pages()) * rows;
}
void UI::cancel()
{
    pressed = -1;
    armed.reset();
    touched.reset();
}
bool UI::update()
{
    auto s = home.snapshot();
    if (s == data) return false;
    for (int i = 0; i < Count; ++i) {
        auto& list = s.groups[i];
        if (!data.groups[i].empty()) {
            auto& id = data.groups[i][cursor[i]].id;
            auto match = std::find_if(list.begin(), list.end(), [&](const auto& e){ return e.id == id; });
            cursor[i] = match == list.end() ? 0 : int(match-list.begin());
        }
    }
    data = std::move(s);
    if (!data.online || (armed && (!selected() || *armed != *selected()))) cancel();
    return true;
}
void UI::activate()
{
    auto e = selected();
    if (!e || !data.online || data.busy || e->service().empty()) return;
    if (tab == Scenes && !armed) {
        armed = *e;
        return;
    }
    home.submit(*e);
    armed.reset();
}
bool UI::key(SDL_Keycode k)
{
    if (k == SDLK_RETURN || k == SDLK_Z || k == SDLK_KP_ENTER) {
        activate();
        return false;
    }
    if (k == SDLK_B || k == SDLK_ESCAPE || k == SDLK_G) {
        bool open = !armed || k == SDLK_G;
        cancel();
        return open;
    }
    cancel();
    int n = int(data.groups[tab].size());
    if (k == SDLK_RIGHT || k == SDLK_LEFT) tab = (tab + (k == SDLK_RIGHT ? 1 : Count-1)) % Count;
    if (n && (k == SDLK_UP || k == SDLK_DOWN))
        cursor[tab] = (cursor[tab] + (k == SDLK_DOWN ? 1 : n-1)) % n;
    if (k == SDLK_Q || k == SDLK_E) page(k == SDLK_Q ? -1 : 1);
    if (k == SDLK_X) home.refresh();
    return false;
}

int UI::hit(int x, int y) const
{
    if (x < 0 || x >= 1024 || y < 0 || y >= 768) return -1;
    if (y < 96) return x < 104 ? apps : (x-104)/230;
    if (y >= footer+10) return x < 154 ? prev : x >= 870 ? next : x >= 500 ? action : -1;
    if (y < first || y >= footer) return -1;
    int index = cursor[tab]/rows*rows + (y-first)/rowHeight;
    if (index >= int(data.groups[tab].size())) return -1;
    return (x >= 774 && tab != Sensors ? control : row) + index%rows;
}
bool UI::pointer(int x, int y, bool down)
{
    int item = hit(x, y);
    if (down) {
        pressed = item;
        touched.reset();
        if (item >= row) touched = data.groups[tab][cursor[tab]/rows*rows + item%10];
        if (item == action && selected()) touched = *selected();
        return false;
    }
    int start = pressed;
    pressed = -1;
    if (start != item || item < 0) return false;
    if (item >= row) {
        int index = cursor[tab]/rows*rows + item%10;
        if (!touched || *touched != data.groups[tab][index]) return false;
        if (index != cursor[tab]) armed.reset();
        cursor[tab] = index;
        if (item >= control) activate();
        else armed.reset();
    } else if (item == action) {
        if (selected() && touched && *selected() == *touched) activate();
    } else {
        cancel();
        if (item == apps) return true;
        if (item < Count) tab = item;
        if (item == prev || item == next) page(item == prev ? -1 : 1);
    }
    return false;
}

void UI::top(SDL_Renderer* renderer, const char* time)
{
    r = renderer;
    box(0,0,1024,768,0,bg);
    stroke(47,69,69,49,6,accent);
    stroke(69,49,91,69,6,accent);
    box(53,67,32,21,3,accent);
    box(65,76,8,12,0,bg);
    text("Home",109,67,300,44,ink);
    text(time,350,67,324,32,ink,1);
    box(725,61,14,14,7,data.online ? accent : 0xd87742);
    text(data.status,756,67,248,28,dim);
    box(36,139,952,387,36,paper);
    box(80,194,278,278,139,tint);
    icon(tab,219,333,accent);
    auto e = selected();
    text(labels[tab],405,221,520,29,accent);
    text(e ? e->name : data.online ? std::string("No ") + labels[tab] : data.status,405,292,550,49,ink);
    std::string state = e ? value(*e) : "";
    if (e && tab == Scenes && !e->service().empty()) state = armed ? "Confirm scene" : "Ready";
    text(state,405,381,550,state.size() > 12 ? 36 : 62,data.online ? ink : dim);
    text(!data.online && e ? "Last known state" : e ? e->id : "",405,455,540,25,dim);
    box(36,554,952,176,30,paper);
    for (int i = 0; i < Count; ++i) {
        auto& list = data.groups[i];
        std::string count = std::to_string(list.size());
        if (i <= Switches) {
            auto on = std::count_if(list.begin(),list.end(),[](const auto& item){ return item.state == "on"; });
            count = std::to_string(on) + " / " + count;
        }
        int x = 36+238*i;
        if (i) box(x,592,2,100,0,line);
        text(count,x,615,238,43,i == tab ? accent : ink,1);
        text(std::string(labels[i]) + (i <= Switches ? " on" : ""),x,675,238,26,dim,1);
    }
}

void UI::bottom(SDL_Renderer* renderer)
{
    r = renderer;
    box(0,0,1024,768,0,bg);
    box(0,0,1024,96,0,paper);
    if (pressed == apps) box(0,0,104,96,0,tint);
    for (int i = 0; i < 4; ++i)
        box(30+i%2*25,26+i/2*25,19,19,5,accent);
    for (int i = 0; i < Count; ++i) {
        int x = 104+i*230;
        if (tab == i || pressed == i) box(x,0,230,96,0,tint);
        if (tab == i) box(x,90,230,6,0,accent);
        box(x,0,2,96,0,line);
        text(labels[i],x,47,230,32,i == tab ? accent : ink,1);
    }
    auto& list = data.groups[tab];
    int p = cursor[tab]/rows;
    if (list.empty()) text(data.online ? std::string("No ") + labels[tab] : data.status,0,373,1024,40,dim,1);
    for (int i = 0; i < rows && p*rows+i < int(list.size()); ++i) {
        int y = first+i*rowHeight;
        auto& item = list[p*rows+i];
        bool focus = cursor[tab] == p*rows+i;
        bool active = data.online && !item.service().empty();
        box(20,y,984,89,13,focus ? accent : paper);
        box(24,y+4,976,81,10,pressed == row+i || pressed == control+i || focus ? tint : paper);
        text(item.name,52,y+44,tab == Sensors ? 555 : 670,32,ink);
        if (active && tab != Sensors) {
            bool on = item.state == "on" || tab == Scenes;
            box(788,y+14,192,61,30,on ? accent : line);
            text(tab == Scenes && armed && focus ? "Confirm" : value(item),788,y+44,192,29,on ? paper : ink,1);
        } else text(value(item),635,y+44,335,28,dim,2);
    }
    for (int i = 0; i < 2; ++i) {
        int x = i ? 875 : 20, d = i ? 1 : -1;
        box(x,674,129,77,18,pressed == prev+i ? tint : paper);
        Color c = pages() > 1 ? ink : line;
        stroke(x+64-d*8,697,x+64+d*8,713,6,c);
        stroke(x+64-d*8,729,x+64+d*8,713,6,c);
    }
    text(std::to_string(p+1)+" / "+std::to_string(pages()),152,712,180,30,dim,1);
    auto e = selected();
    bool active = e && !e->service().empty() && data.online && !data.busy;
    std::string hint = !data.online ? "Offline" : data.busy ? "Sending…" :
        !e ? "" : tab == Sensors ? "Read only" : !active ? "Unavailable" :
        tab == Scenes ? (armed ? "A   Confirm" : "A   Run scene") : e->state == "on" ? "A   Turn off" : "A   Turn on";
    if (!data.feedback.empty() && !data.busy) text(data.feedback,339,712,157,22,dim,1);
    if (active) box(500,674,350,77,18,pressed == action ? tint : paper);
    text(hint,500,712,350,30,active ? accent : dim,1);
}
