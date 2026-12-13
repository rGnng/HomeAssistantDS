#include "ui.hpp"
#include <SDL3/SDL_main.h>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <memory>
#include <unordered_map>
#ifdef WITH_SWITCHDS
#include "switchds/client.hpp"
#include "backlight.hpp"
#include "controller.hpp"
#endif

namespace {
struct Options {
    bool kiosk = false, swap = false, demo = false, check = false, clock24 = true;
    int theme = 1, accent = 0;
    const char* snapshot = nullptr;
};

struct Screen {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;

    ~Screen()
    {
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
    }

    bool create(SDL_DisplayID display)
    {
        auto props = SDL_CreateProperties();
        SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "HomeAssistantDS");
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, display ? 1024 : 512);
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, 768);
        SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, !display);
        if (display) {
            int pos = SDL_WINDOWPOS_CENTERED_DISPLAY(display);
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, pos);
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, pos);
        }
        window = SDL_CreateWindowWithProperties(props);
        SDL_DestroyProperties(props);
        if (!window || (display && !SDL_SetWindowFullscreen(window, true))) return false;
        renderer = SDL_CreateRenderer(window, nullptr);
        return renderer && SDL_SetRenderLogicalPresentation(renderer, 1024, display ? 768 : 1536,
                                                           SDL_LOGICAL_PRESENTATION_LETTERBOX);
    }
};

#ifndef WITH_SWITCHDS
SDL_Keycode controllerKey(SDL_Gamepad*, Uint8 b)
{
    switch (b) {
    case SDL_GAMEPAD_BUTTON_EAST: return SDLK_RETURN;
    case SDL_GAMEPAD_BUTTON_SOUTH: return SDLK_B;
    case SDL_GAMEPAD_BUTTON_NORTH: return SDLK_X;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return SDLK_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return SDLK_RIGHT;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return SDLK_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return SDLK_DOWN;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return SDLK_Q;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return SDLK_E;
    default: return SDLK_UNKNOWN;
    }
}
#endif

int run(Options opts)
{
    Screen upper, lower;
    if (opts.kiosk) {
        SDL_HideCursor();
        int n = 0;
        auto* screens = SDL_GetDisplays(&n);
        bool ok = n >= 2 && upper.create(screens[opts.swap]) && lower.create(screens[!opts.swap]);
        SDL_free(screens);
        if (!ok) return 1;
    } else if (!upper.create(0)) return 1;
    auto& touch = opts.kiosk ? lower : upper;
    Home home(opts.demo);
    UI ui(home, opts.theme == 1);
    bool dirty = true;
    bool quit = false;
#ifdef WITH_SWITCHDS
    SwitchClient apps(switchds::App::Home);
    apps.attach(opts.kiosk);
    ScreenBacklight backlight;
    bool restore = opts.kiosk;
#endif
    auto openMenu = [&] {
#ifdef WITH_SWITCHDS
        apps.open(opts.theme, opts.accent, opts.clock24);
#else
        quit = true;
#endif
    };
    auto key = [&](SDL_Keycode k, bool down, bool repeat) {
#ifdef WITH_SWITCHDS
        if (apps.visible()) {
            apps.key(k,down,repeat);
            return;
        }
#endif
        if (!down || (repeat && k != SDLK_UP && k != SDLK_DOWN)) return;
        if (ui.key(k)) openMenu();
    };
    using Pad = std::unique_ptr<SDL_Gamepad, decltype(&SDL_CloseGamepad)>;
    std::unordered_map<SDL_JoystickID, Pad> pads;
    std::time_t minute = 0;
    Uint64 update = 0;
    bool logged = false;
    while (!quit) {
#ifdef WITH_SWITCHDS
        auto event = apps.poll();
        if (event == SwitchClient::Event::Release) return 0;
        dirty |= event == SwitchClient::Event::Redraw;
#endif
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: return 0;
            case SDL_EVENT_GAMEPAD_ADDED:
                pads.try_emplace(e.gdevice.which, SDL_OpenGamepad(e.gdevice.which), SDL_CloseGamepad);
                break;
            case SDL_EVENT_GAMEPAD_REMOVED:
                pads.erase(e.gdevice.which);
                [[fallthrough]];
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                ui.cancel();
#ifdef WITH_SWITCHDS
                apps.cancelInput();
#endif
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                if (auto pad = pads.find(e.gbutton.which); pad != pads.end())
                    key(controllerKey(pad->second.get(), e.gbutton.button), e.gbutton.down, false);
                break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                key(e.key.key, e.key.down, e.key.repeat);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                if (e.button.windowID != SDL_GetWindowID(touch.window) || e.button.button != SDL_BUTTON_LEFT)
                    continue;
                SDL_ConvertEventToRenderCoordinates(touch.renderer, &e);
                int x = int(e.button.x), y = int(e.button.y) - (opts.kiosk ? 0 : 768);
#ifdef WITH_SWITCHDS
                if (apps.visible()) {
                    apps.pointer(x,y,e.button.down ? 0 : 2);
                    break;
                }
#endif
                if (ui.pointer(x,y,e.button.down)) openMenu();
                break;
            }
            case SDL_EVENT_WINDOW_EXPOSED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            case SDL_EVENT_RENDER_TARGETS_RESET: break;
            default: continue;
            }
            dirty = true;
        }
        if (SDL_GetTicks() >= update || dirty) {
            dirty |= ui.update();
            update = SDL_GetTicks() + 150;
            if (!logged && home.snapshot().online) {
                SDL_Log("Home dashboard ready");
                logged = true;
            }
        }
        auto now = std::time(nullptr);
        if (dirty || minute != now/60) {
            char time[32]{};
            minute = now/60;
            std::strftime(time, sizeof(time), opts.clock24 ? "%H:%M" : "%I:%M %p", std::localtime(&now));
            ui.top(upper.renderer, time);
            if (opts.kiosk && !SDL_RenderPresent(upper.renderer)) return 1;
            SDL_Rect bottom{0,768,1024,768};
            if (!opts.kiosk) SDL_SetRenderViewport(touch.renderer, &bottom);
#ifdef WITH_SWITCHDS
            if (apps.hasFrame()) apps.draw(touch.renderer);
            else
#endif
            ui.bottom(touch.renderer);
            SDL_SetRenderViewport(touch.renderer, nullptr);
            if (!SDL_RenderPresent(touch.renderer)) return 1;
#ifdef WITH_SWITCHDS
            if (restore) {
                backlight.restore();
                restore = false;
            }
#endif
            dirty = false;
        }
        SDL_Delay(16);
    }
    return 0;
}

int snapshot(const Options& opts)
{
    Home home(true);
    UI ui(home, opts.theme == 1);
    ui.update();
    auto* surface = SDL_CreateSurface(1024,1536,SDL_PIXELFORMAT_RGBA32);
    auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    bool ok = false;
    if (renderer) {
        ui.top(renderer, "09:41");
        SDL_Rect viewport{0,768,1024,768};
        SDL_SetRenderViewport(renderer,&viewport);
        ui.bottom(renderer);
        ok = SDL_FlushRenderer(renderer) && SDL_SaveBMP(surface,opts.snapshot);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    return ok ? 0 : 1;
}
}

int main(int argc, char** argv)
{
    Options opts;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--kiosk") opts.kiosk = true;
        else if (arg == "--swap-displays") opts.swap = true;
        else if (arg == "--demo") opts.demo = true;
        else if (arg == "--check") opts.check = true;
        else if (arg == "--12h") opts.clock24 = false;
        else if (arg == "--theme" && i+1 < argc) opts.theme = SDL_atoi(argv[++i]);
        else if (arg == "--accent" && i+1 < argc) opts.accent = SDL_atoi(argv[++i]);
        else if (arg == "--snapshot" && i+1 < argc) opts.snapshot = argv[++i];
        else return 2;
    }
    if (opts.check) {
        Home home(false);
        for (int i = 0; i < 80; ++i) {
            auto s = home.snapshot();
            if (s.status != "Connecting") {
                std::printf("%s\n",s.status.c_str());
                if (!s.online) return 1;
                auto board = Dashboard::load();
                if (board.invalid) { std::puts("Invalid dashboard"); return 1; }
                if (!board.pages.empty()) {
                    int slots=0, aux=0, missing=0;
                    for (auto& page:board.pages) for (auto& item:page.slots) {
                        if (item.id.empty()) continue;
                        ++slots;
                        if (!lookup(s.groups,item.id)) ++missing;
                        if (!item.aux.empty()) {
                            ++aux;
                            if (!lookup(s.groups,item.aux)) ++missing;
                        }
                    }
                    std::printf("Pages %zu, slots %d, auxiliary %d, missing %d\n",board.pages.size(),slots,aux,missing);
                    return missing ? 1 : 0;
                }
                for (int n = 0; n < Count; ++n) std::printf("%s %zu\n",labels[n],s.groups[n].size());
                return 0;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return 1;
    }
#ifdef WITH_SWITCHDS
    if (!opts.snapshot && opts.kiosk && !SwitchClient::claimDisplays()) return 1;
#endif
    SDL_SetAppMetadata("HomeAssistantDS","0.1","org.rgnng.homeassistantds");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"1");
    if (!SDL_Init(opts.snapshot ? 0 : SDL_INIT_VIDEO | SDL_INIT_GAMEPAD) || !TTF_Init()) return 1;
    int result = 1;
    try {
        result = opts.snapshot ? snapshot(opts) : run(opts);
    } catch (const std::exception& e) {
        SDL_Log("%s", e.what());
    }
    if (result) SDL_Log("Display failure: %s",SDL_GetError());
    TTF_Quit();
    SDL_Quit();
    return result;
}
