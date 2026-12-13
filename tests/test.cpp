#include "ui.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace std::chrono_literals;

void require(bool condition)
{
    if (!condition) throw std::runtime_error("Unexpected result");
}
int main()
{
    {
        Home demo(true);
        UI ui(demo,true);
        ui.update();
        auto tap = [&](int x, int y) {
            ui.pointer(x,y,true);
            ui.pointer(x,y,false);
            ui.update();
        };
        tap(120,244);
        require(demo.snapshot().groups[Lights][1].state == "off");
        ui.key(SDLK_RETURN);
        ui.update();
        require(demo.snapshot().groups[Lights][1].state == "on");
        tap(862,244);
        require(demo.snapshot().groups[Lights][1].state == "off");
        require(ui.key(SDLK_G));
    }
    Home home(false);
    auto wait = [&] {
        for (int i = 0; i < 200; ++i) {
            auto s = home.snapshot();
            if (s.status != "Connecting" && !s.busy) return s;
            std::this_thread::sleep_for(10ms);
        }
        throw std::runtime_error("Worker timeout");
    };
    auto s = wait();
    require(s.online && s.groups[Lights].size() == 2 && s.groups[Sensors].size() == 2);
    require(!home.submit(s.groups[Sensors][0]) && !home.submit(s.groups[Sensors][1]));
    require(!home.submit(s.groups[Lights][1]));
    auto lamp = s.groups[Lights][0];
    require(lamp.name == "Desk" && home.submit(lamp));
    require(wait().groups[Lights][0].state == "on" && !home.submit(lamp));
    require(home.submit(s.groups[Switches][0]));
    require(wait().feedback == "Action failed");
    UI ui(home,true);
    ui.update();
    ui.key(SDLK_RIGHT);
    ui.key(SDLK_RIGHT);
    ui.key(SDLK_RETURN);
    require(!home.snapshot().busy);
    require(!ui.key(SDLK_B));
    ui.key(SDLK_RETURN);
    require(!home.snapshot().busy);
    ui.key(SDLK_RETURN);
    require(wait().feedback == "Sent");
    home.refresh();
    for (int i = 0; i < 200 && home.snapshot().online; ++i) std::this_thread::sleep_for(10ms);
    require(home.snapshot().status == "Access denied" && !home.submit(s.groups[Scenes][0]));
    std::cout << "Mock API checks passed\n";
}
