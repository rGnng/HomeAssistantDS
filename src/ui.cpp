#include "ui.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>

namespace {
constexpr int apps=100, back=101, edit=102, previous=103, next=104, clear=105, apply=106, refresh=107;
constexpr int minus=20, plus=30;
constexpr const char* attrs[] = {"hvac_mode","temperature","fan_mode","swing_mode"};
constexpr const char* names[] = {"Mode","Target","Fan","Swing"};
std::string number(double v)
{
    char s[48];
    std::snprintf(s,sizeof(s),"%.1f",v);
    std::string value(s);
    if (value.ends_with(".0")) value.resize(value.size()-2);
    return value;
}
std::string upper(std::string s)
{
    if (s=="fan_only") return "Fan";
    if (s.empty()) return "—";
    if (s[0]>='a' && s[0]<='z') s[0] -= 32;
    return s;
}
std::string settingValue(const Entity& e, int n)
{
    if (n==0) return e.state;
    if (n==1) return e.ac.target ? number(*e.ac.target) : "";
    return n==2 ? e.ac.fan : e.ac.swing;
}
int wrap(int n,int count) { return count ? (n+count)%count : 0; }
bool sensor(const Slot& s) { return s.id.starts_with("sensor.") || s.id.starts_with("binary_sensor."); }
SDL_Color rgb(Uint32 v) { return {Uint8(v >> 16), Uint8(v >> 8), Uint8(v), 255}; }
std::string value(const Entity& e)
{
    if (e.state == "unavailable") return "Unavailable";
    if (e.id.starts_with("scene.")) return "Run";
    if (e.state == "unknown") return "Unknown";
    if (e.id.starts_with("climate.")) return upper(e.state) + (e.ac.target ? "   "+number(*e.ac.target)+e.ac.unit : "");
    if (e.state == "on") return "On";
    if (e.state == "off") return "Off";
    return e.state + (e.unit.empty() ? "" : " " + e.unit);
}
}

UI::UI(Home& home, bool light) : home(home)
{
    demo = home.snapshot().status == "Demo";
    if (demo) {
        Page sample{"Home"};
        const char* ids[] = {"light.living","light.desk","climate.room","switch.office",
                             "sensor.patio","sensor.living","sensor.hum","sensor.bed"};
        for (int i=0;i<8;++i) sample.slots[i].id = ids[i];
        sample.slots[2].modes = {"heat"};
        sample.slots[2].aux = "switch.office";
        board.pages.push_back(sample);
    } else board = Dashboard::load();
    automatic = board.pages.empty() && !board.invalid;
    if (board.pages.empty()) board.pages.push_back(Page{board.invalid ? "Check dashboard file" : "Home"});
    layout();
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
        TTF_CloseFont(pair.main);
        TTF_CloseFont(pair.kana);
        TTF_CloseFont(pair.han);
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
    auto& [font, fallback, han] = fonts[size];
    if (!font) {
        auto dir = std::filesystem::path(SDL_GetBasePath()) / "fonts";
        font = TTF_OpenFont((dir / (size >= 32 ? "SpaceGrotesk-Bold.ttf" : "SpaceGrotesk-Medium.ttf")).c_str(), size);
        fallback = TTF_OpenFont((dir / "MPLUS1p-Regular.ttf").c_str(), size);
        if (!font || !fallback) throw std::runtime_error("Cannot load fonts");
        TTF_AddFallbackFont(font, fallback);
        han = TTF_OpenFont((dir / "DroidSansFallbackFull.ttf").c_str(),size);
        if (han) TTF_AddFallbackFont(font,han);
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

const Slot& UI::entry(int i) const { return board.pages[page].slots[i]; }
const Entity* UI::get(int i) const { return lookup(data.groups,entry(i).id); }
std::string UI::name(int i) const
{
    if (!entry(i).name.empty()) return entry(i).name;
    if (auto* e=get(i)) return e->name;
    return entry(i).id.empty() ? "Empty" : entry(i).id;
}

void UI::layout()
{
    readings.clear();
    controls.clear();
    for (int i=0; i<8; ++i) {
        if (entry(i).id.empty()) continue;
        if (sensor(entry(i)) && readings.size()<4) readings.push_back(i);
        else controls.push_back(i);
    }
    focus = 0;
}

bool UI::update()
{
    auto s = home.snapshot();
    if (s==data) return false;
    data = std::move(s);
    if (automatic && data.online) {
        board = Dashboard::automatic(data.groups);
        automatic = false;
        layout();
        cancel();
    }
    if (!data.online || (armed && (!lookup(data.groups,armed->id) || *lookup(data.groups,armed->id)!=*armed)))
        cancel();
    if (view==AC && !get(slot)) view=Main;
    return true;
}

void UI::cancel()
{
    armed.reset();
    touched.reset();
    pressed = -1;
    draft.clear();
    error.clear();
}

void UI::changePage(int delta)
{
    if (view==Picker) {
        int pages = (int(options.size())+5)/6;
        if (pages>1) choice = wrap(choice/6+delta,pages)*6;
    } else if (view!=AC && board.pages.size()>1) {
        page = wrap(page+delta,board.pages.size());
        layout();
        slot=0;
        cancel();
    }
}

void UI::pick(int delta)
{
    group=wrap(group+delta,Count);
    choice=0;
    options=data.groups[group];
    for (int i=0;i<int(options.size());++i)
        if (options[i].id==entry(slot).id) choice=i;
    view=Picker;
}

void UI::save(Slot replacement)
{
    auto changed=board;
    changed.pages[page].slots[slot]=std::move(replacement);
    if (!demo && !changed.save()) {
        error="Save failed";
        return;
    }
    board=std::move(changed);
    layout();
    view=Edit;
    cancel();
}

void UI::adjust(int delta)
{
    auto* e=get(slot);
    if (!e || !data.online || data.busy || setting>=4 || e->state=="unavailable" || e->state=="unknown") return;
    const auto& ac=e->ac;
    auto current=settingValue(*e,setting);
    auto value=draft.empty()?current:draft;
    if (setting==1) {
        if (!ac.target || ac.minimum>=ac.maximum || ac.step<=0) return;
        value=number(std::clamp(std::stod(value)+delta*ac.step,ac.minimum,ac.maximum));
    } else {
        auto choices = setting==0 ? ac.modes : setting==2 ? ac.fans : ac.swings;
        auto& allowed=entry(slot).modes;
        if (setting==0 && !allowed.empty()) {
            std::erase_if(choices,[&](auto& v) {
                return v!="off" && std::find(allowed.begin(),allowed.end(),v)==allowed.end();
            });
        }
        if (choices.empty()) return;
        auto it=std::find(choices.begin(),choices.end(),value);
        value=it==choices.end()?choices.front():choices[wrap(int(it-choices.begin())+delta,choices.size())];
    }
    draft=value==current ? "" : value;
    armed=draft.empty()?std::nullopt:std::optional<Entity>(*e);
}

void UI::action(int id)
{
    error.clear();
    if (id==back) {
        if (armed) { cancel(); return; }
        view=view==Picker?Edit:Main;
        cancel();
    } else if (id==edit && !board.invalid && !automatic) {
        slot=controls.empty()?0:controls[focus];
        view=Edit;
        cancel();
    } else if (id==previous || id==next) changePage(id==next?1:-1);
    else if (id==refresh) home.refresh();
    else if (view==Main) {
        if (id<0 || id>=int(controls.size())) return;
        focus=id;
        slot=controls[id];
        auto* e=get(slot);
        if (!e || !data.online || data.busy) return;
        if (e->id.starts_with("climate.")) {
            cancel();
            setting=0;
            view=AC;
        } else if (!e->service().empty()) {
            if (e->id.starts_with("scene.") && (!armed || *armed!=*e)) {
                armed=*e;
                return;
            }
            home.submit(*e);
            cancel();
        }
    } else if (view==Edit && id>=0 && id<8) {
        slot=id;
        group=0;
        for (int g=0;g<Count;++g)
            for (auto& e:data.groups[g])
                if (e.id==entry(slot).id) group=g;
        pick(0);
    } else if (view==Picker) {
        if (id==clear) save({});
        else if (id>=10 && id<10+Count) pick(id-10-group);
        else if (id>=200 && id-200<int(options.size())) {
            id-=200;
            if (options[id].id==entry(slot).id) view=Edit;
            else {
                Slot s;
                s.id=options[id].id;
                save(s);
            }
        }
    } else if (view==AC) {
        if (id==apply && armed && !draft.empty() && setting<4) {
            if (home.submit(*armed,attrs[setting],draft)) cancel();
        } else if (id==4) {
            cancel();
            setting=4;
            if (auto* e=lookup(data.groups,entry(slot).aux); e && !e->id.starts_with("scene.")) home.submit(*e);
        } else if ((id>=minus && id<minus+4) || (id>=plus && id<plus+4)) {
            if (setting!=id%10) cancel();
            setting=id%10;
            adjust(id>=plus?1:-1);
        } else if (id>=0 && id<4) {
            if (setting!=id) cancel();
            setting=id;
        }
    }
}

bool UI::key(SDL_Keycode k)
{
    if (k==SDLK_G) { cancel(); return true; }
    if (k==SDLK_B || k==SDLK_ESCAPE) {
        if (view==Main && !armed) return true;
        action(back);
    } else if (k==SDLK_X) action(refresh);
    else if (k==SDLK_Y && view==Main) action(edit);
    else if (k==SDLK_Q || k==SDLK_E) action(k==SDLK_Q?previous:next);
    else if (k==SDLK_RETURN || k==SDLK_Z || k==SDLK_KP_ENTER) {
        if (view==Main) action(focus);
        else if (view==Edit) action(slot);
        else if (view==Picker) action(200+choice);
        else action(setting==4?4:!draft.empty()?apply:plus+setting);
    } else if (k==SDLK_UP || k==SDLK_DOWN || k==SDLK_LEFT || k==SDLK_RIGHT) {
        const bool horizontal=k==SDLK_LEFT || k==SDLK_RIGHT;
        const int d=k==SDLK_UP || k==SDLK_LEFT ? -1 : 1;
        if (view==AC && horizontal) { adjust(d); return false; }
        cancel();
        if (view==Picker) {
            if (horizontal) pick(d);
            else choice=wrap(choice+d,options.size());
        } else if (view==AC) setting=wrap(setting+d,entry(slot).aux.empty()?4:5);
        else {
            int& pos=view==Main?focus:slot;
            int n=view==Main?int(controls.size()):8;
            if (n<=1) return false;
            if (horizontal) pos=wrap(pos+d,n);
            else {
                int column=pos%2, rows=(n+1-column)/2;
                pos=wrap(pos/2+d,rows)*2+column;
                if (rows==1 && n<=3) pos=wrap(pos+d,n);
            }
        }
    }
    return false;
}
int UI::hit(int x,int y) const
{
    if (x<0 || y<0 || x>=1024 || y>=768) return -1;
    if (y<100) {
        if (x<132) return view==Main ? apps : back;
        if (view==Main && x>=830) return edit;
        if (view==Picker && x>=830 && !entry(slot).id.empty()) return clear;
        return -1;
    }
    if (y>=660) {
        if (view==AC) return x>=700 && !draft.empty()?apply:x<400 && !draft.empty()?back:-1;
        if (view==Picker || board.pages.size()>1) {
            if (x<200) return previous;
            if (x>=824) return next;
        } else if (view==Main && x<250) return refresh;
        return -1;
    }
    if (view==Picker) {
        if (y<184) return 10+x*Count/1024;
        int idx=choice/6*6+(y-184)/79;
        if (y<658 && idx<int(options.size())) return 200+idx;
    } else if (view==AC) {
        int i=(y-100)/112;
        if (i==4) return entry(slot).aux.empty()?-1:4;
        return x<555?i:(x<765?minus:plus)+i;
    } else {
        int rows=view==Edit?4:std::max(2,(int(controls.size())+1)/2);
        int h=560/rows, n=(y-100)/h*2+x/512;
        if (y<108 || (y-108)%h>=h-16 || x<28 || x>=996 || (x>=502 && x<522)) return -1;
        if ((view==Edit && n<8) || (view==Main && n<int(controls.size()))) return n;
    }
    return -1;
}

bool UI::pointer(int x,int y,bool down)
{
    int id=hit(x,y);
    const Entity* e=nullptr;
    if (view==Main && id>=0 && id<int(controls.size())) e=get(controls[id]);
    if (view==AC && id!=back) e=id==4?lookup(data.groups,entry(slot).aux):get(slot);
    if (down) {
        pressed=id;
        touched=e?std::optional<Entity>(*e):std::nullopt;
        return false;
    }
    bool ok=pressed==id && id>=0 && (e?(touched && *touched==*e):!touched);
    pressed=-1;
    touched.reset();
    if (!ok) return false;
    if (id==apps) { cancel(); return true; }
    action(id);
    return false;
}

void UI::button(int id,int x,int y,int w,std::string title,bool active)
{
    box(x,y,w,72,19,pressed==id ? line : active ? accent : paper);
    text(title,x+8,y+36,w-16,29,active && pressed!=id ? bg : ink,1);
}

void UI::icon(int kind,int x,int y,Color c,Color fill)
{
    auto lineTo=[&](int a,int b,int u,int v) { stroke(x+a,y+b,x+u,y+v,5,c); };
    auto circle=[&](int radius,Color color) { box(x-radius,y-radius,2*radius,2*radius,radius,color); };
    if (kind==Climate) {
        for (int i=0;i<6;++i) {
            double a=i*1.04719755;
            auto arm=[&](int u,int v){lineTo(18*cos(a),18*sin(a),u*cos(a)-v*sin(a),u*sin(a)+v*cos(a));};
            lineTo(0,0,29*cos(a),29*sin(a));
            arm(24,7); arm(24,-7);
        }
    } else if (kind==Lights) {
        circle(21,c); circle(16,fill);
        box(x-9,y+14,18,9,3,c);
        box(x-7,y+26,14,5,2,c);
    } else if (kind==Sensors) {
        box(x-9,y-27,18,45,9,c);
        box(x-4,y-22,8,34,4,fill);
        box(x-14,y+1,28,28,14,c);
        box(x-9,y+6,18,18,9,fill);
        box(x-3,y-8,6,23,3,c);
        box(x-6,y+9,12,12,6,c);
    } else if (kind==Scenes) {
        lineTo(-14,-20,20,0); lineTo(20,0,-14,20); lineTo(-14,20,-14,-20);
    } else {
        circle(24,c); circle(19,fill);
        box(x-9,y-26,18,17,0,fill);
        lineTo(0,-28,0,0);
    }
}

void UI::top(SDL_Renderer* renderer,const char* time)
{
    r=renderer;
    box(0,0,1024,768,0,bg);
    text(board.pages[page].title,40,68,440,48,ink);
    box(546,61,14,14,7,data.online ? accent : 0xd67d45);
    text(data.status,578,68,220,27,dim);
    text(time,756,68,230,38,ink,2);
    if (readings.empty()) {
        auto* e=controls.empty()?nullptr:get(controls[focus]);
        box(30,142,964,594,36,paper);
        text(controls.empty()?"No devices":name(controls[focus]),68,331,888,46,dim,1);
        text(e?value(*e):data.status,68,455,888,78,ink,1);
        return;
    }
    int count=readings.size();
    for (int j=0;j<count;++j) {
        int i=readings[j],x=30+j%2*492,y=138+j/2*306;
        int w=count==1 || (count==3 && j==2)?964:472;
        int h=count<=2?594:288;
        auto* e=get(i);
        bool valid=e && e->state!="unknown" && e->state!="unavailable";
        auto color=data.online && valid?ink:dim;
        box(x,y,w,h,30,paper);
        text(name(i),x+34,y+57,w-134,33,dim);
        if (e && e->unit=="%") {
            int cx=x+w-61,cy=y+57;
            stroke(cx,cy-26,cx-16,cy,5,accent);
            stroke(cx,cy-26,cx+16,cy,5,accent);
            box(cx-19,cy-8,38,34,17,accent);
            box(cx-14,cy-5,28,26,13,paper);
            for (int k=0; k<=14; ++k)
                box(cx-k,cy-17+3*k/2,2*k+1,2,0,paper);
        } else if (e && (e->unit=="°C" || e->unit=="°F")) {
            icon(Sensors,x+w-61,y+57,accent,paper);
        }
        int mid=y+h/2+22;
        std::string v=valid ? e->state : "—";
        text(v,x+30,mid,w-150,v.size()<=5?96:54,color);
        if (valid) text(e->unit,x+w-152,mid+17,114,39,dim,2);
        if (!data.online) text("Last known",x+36,y+h-33,w-72,24,dim);
        else if (!valid) text("Unavailable",x+36,y+h-33,w-72,24,dim);
    }
}

void UI::remote()
{
    for (int i=0;i<4;++i) box(50+i%2*26,30+i/2*26,20,20,6,pressed==apps?dim:accent);
    text("Controls",132,51,430,40,ink);
    button(edit,828,15,168,"Y   Edit");
    int n=int(controls.size()), rows=std::max(2,(n+1)/2);
    if (!n) text(automatic?data.status:board.invalid?"Check dashboard file":"No controls",0,366,1024,40,dim,1);
    for (int j=0;j<n;++j) {
        int i=controls[j],x=28+j%2*494,y=108+j/2*(560/rows),h=560/rows-16;
        auto* e=get(i);
        bool ac=entry(i).id.starts_with("climate.");
        bool valid=e && data.online && e->state!="unavailable";
        bool on=valid && (e->state=="on" || (ac && e->state!="off" && e->state!="unknown"));
        Color fill=pressed==j ? line : on?tint:paper;
        Color color=!valid?dim:on?accent:ink;
        box(x,y,474,h,26,focus==j?accent:fill);
        box(x+5,y+5,464,h-10,21,fill);
        std::string v=valid?value(*e):data.online?"Unavailable":"—";
        if (armed && e && *armed==*e) v="Confirm";
        int kind=ac?Climate:entry(i).id.starts_with("light.")?Lights:entry(i).id.starts_with("scene.")?Scenes:Switches;
        if (rows==2) {
            icon(kind,x+60,y+61,color,fill);
            if (valid && (kind==Lights || kind==Switches) && !e->service().empty()) {
                box(x+348,y+36,92,51,25,on?accent:line);
                box(x+(on?395:353),y+41,41,41,20,paper);
            }
            if (ac) {
                stroke(x+410,y+43,x+425,y+58,5,dim);
                stroke(x+425,y+58,x+410,y+73,5,dim);
            }
            text(name(i),x+32,y+143,410,40,ink);
            text(v,x+32,y+207,410,34,color);
        } else {
            text(name(i),x+27,y+h/2-23,420,32,ink);
            text(v,x+27,y+h/2+24,420,28,color);
        }
    }
    if (board.pages.size()==1) {
        button(refresh,28,678,200,"X   Refresh");
        text(data.busy?"Sending…":data.feedback,246,714,288,25,dim,1);
        std::string hint;
        if (n) {
            auto* e=get(controls[focus]);
            if (data.online && e && e->id.starts_with("climate.")) hint="A   Climate settings";
            else if (data.online && e && !e->service().empty())
                hint=armed?"A   Confirm":e->id.starts_with("scene.")?"A   Run scene":e->state=="on"?"A   Turn off":"A   Turn on";
        }
        text(hint,540,714,443,30,dim,2);
    }
}
void UI::editor()
{
    if (view==Edit) {
        text("Edit dashboard",174,51,735,40,ink);
        for (int i=0;i<8;++i) {
            int x=28+i%2*494,y=108+i/2*140;
            box(x,y,474,124,22,slot==i?accent:paper);
            box(x+4,y+4,466,116,18,pressed==i?tint:paper);
            text(std::to_string(i+1),x+15,y+62,49,30,accent,1);
            text(name(i),x+76,y+43,375,32,ink);
            text(entry(i).id,x+76,y+86,375,22,dim);
        }
        if (board.pages.size()==1) text("A   Choose device",0,714,1024,29,dim,1);
        return;
    }
    text("Slot "+std::to_string(slot+1),174,51,620,40,ink);
    if (!entry(slot).id.empty()) button(clear,828,15,168,"Clear");
    for (int i=0;i<Count;++i) {
        int x=i*1024/Count;
        box(x,100,1024/Count,78,0,i==group?tint:paper);
        text(labels[i],x,139,1024/Count,29,i==group?accent:dim,1);
    }
    for (int i=0;i<6;++i) {
        int idx=choice/6*6+i, y=184+i*79;
        if (idx>=int(options.size())) break;
        auto& e=options[idx];
        box(20,y,984,77,12,idx==choice?accent:paper);
        box(24,y+4,976,69,9,idx==choice || pressed==200+idx?tint:paper);
        text(e.name,42,y+39,478,30,ink);
        text(e.id,534,y+39,440,23,dim,2);
    }
    if (options.empty()) text("No devices",0,412,1024,36,dim,1);
}

void UI::climate()
{
    auto* e=get(slot);
    if (!e) return;
    text(name(slot),174,51,520,39,ink);
    if (e->ac.room) text("Room   "+number(*e->ac.room)+e->ac.unit,704,51,290,29,dim,2);
    auto& aux=entry(slot).aux;
    for (int i=0; i<(aux.empty()?4:5); ++i) {
        int y=106+i*112;
        box(24,y,976,100,20,i==setting?accent:paper);
        box(28,y+4,968,92,16,i==setting?tint:paper);
        if (i==4) {
            auto* a=lookup(data.groups,aux);
            auto& label=entry(slot).auxName;
            text(!label.empty()?label:a?a->name:"Auxiliary",54,y+50,638,32,ink);
            text(a?value(*a):"Unavailable",708,y+50,252,31,accent,2);
        } else {
            text(names[i],54,y+50,212,32,ink);
            auto v=setting==i && !draft.empty()?draft:settingValue(*e,i);
            if (!v.empty() && i==1) v+=e->ac.unit;
            text(upper(v),272,y+50,256,32,ink,2);
            button(minus+i,578,y+14,172,"−");
            button(plus+i,788,y+14,172,"+");
        }
    }
    text(!draft.empty()?"B   Cancel":data.busy?"Sending…":data.feedback,44,714,590,29,dim);
    if (!draft.empty()) button(apply,714,678,281,"A   Apply",true);
}

void UI::bottom(SDL_Renderer* renderer)
{
    r=renderer;
    box(0,0,1024,768,0,bg);
    if (view==Main) remote();
    else {
        button(back,20,15,128,"Back");
        if (view==AC) climate();
        else editor();
    }
    if (view==Picker || (view!=AC && board.pages.size()>1)) {
        int n=view==Picker?std::max(1,(int(options.size())+5)/6):int(board.pages.size());
        int current=view==Picker?choice/6+1:page+1;
        button(previous,28,678,170,"Prev");
        button(next,826,678,170,"Next");
        text(error.empty()?std::to_string(current)+" / "+std::to_string(n):error,210,714,604,29,dim,1);
    }
}
