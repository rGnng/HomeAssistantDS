#include "dashboard.hpp"
#include <json-c/json.h>
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace {
using Json = std::unique_ptr<json_object, decltype(&json_object_put)>;
std::string path()
{
    auto home = std::getenv("HOME");
    return home ? std::string(home) + "/.config/homeassistantds/dashboard.json" : "";
}
std::string field(json_object* obj, const char* key)
{
    auto* v = json_object_object_get(obj,key);
    return json_object_is_type(v,json_type_string) ? json_object_get_string(v) : "";
}
void put(json_object* obj, const char* key, const std::string& text)
{
    if (!text.empty()) json_object_object_add(obj,key,json_object_new_string(text.c_str()));
}
}

bool Page::empty() const
{
    return std::all_of(slots.begin(),slots.end(),[](auto& s){return s.id.empty();});
}

const Entity* lookup(const Groups& groups, const std::string& id)
{
    if (!id.empty())
        for (auto& group : groups)
            for (auto& e : group)
                if (e.id == id) return &e;
    return nullptr;
}

Dashboard Dashboard::load()
{
    auto file = path();
    struct stat st{};
    if (lstat(file.c_str(),&st)) return {{}, errno != ENOENT};
    Dashboard bad{{},true}, result;
    if (!S_ISREG(st.st_mode) || st.st_uid != getuid() || (st.st_mode & 077)) return bad;
    Json doc(json_object_from_file(file.c_str()),json_object_put);
    auto* pages = json_object_object_get(doc.get(),"pages");
    if (!json_object_is_type(pages,json_type_array)) return bad;
    size_t n = json_object_array_length(pages);
    if (!n || n > 128) return bad;
    for (size_t i=0; i<n; ++i) {
        auto* obj = json_object_array_get_idx(pages,i);
        Page page{field(obj,"title")};
        auto* slots = json_object_object_get(obj,"slots");
        if (!json_object_is_type(slots,json_type_array) || json_object_array_length(slots)!=8) return bad;
        if (page.title.empty()) page.title = "Page " + std::to_string(i+1);
        for (size_t j=0; j<8; ++j) {
            auto* item = json_object_array_get_idx(slots,j);
            if (!item) continue;
            auto& s = page.slots[j];
            s = {field(item,"id"),field(item,"name"),field(item,"aux"),field(item,"aux_name"),{}};
            if (s.id.empty()) return bad;
            auto* modes = json_object_object_get(item,"modes");
            if (modes && !json_object_is_type(modes,json_type_array)) return bad;
            if (modes) for (size_t k=0; k<json_object_array_length(modes); ++k) {
                auto* v = json_object_array_get_idx(modes,k);
                if (!json_object_is_type(v,json_type_string)) return bad;
                s.modes.emplace_back(json_object_get_string(v));
            }
        }
        result.pages.push_back(std::move(page));
    }
    return result;
}

bool Dashboard::save() const
{
    if (invalid || pages.empty() || pages.size()>128 || path().empty()) return false;
    Json doc(json_object_new_object(),json_object_put);
    auto* array = json_object_new_array();
    json_object_object_add(doc.get(),"pages",array);
    for (auto& page : pages) {
        auto* obj = json_object_new_object();
        json_object_array_add(array,obj);
        put(obj,"title",page.title);
        auto* slots = json_object_new_array();
        json_object_object_add(obj,"slots",slots);
        for (auto& s : page.slots) {
            if (s.id.empty()) {
                json_object_array_add(slots,nullptr);
                continue;
            }
            auto* item = json_object_new_object();
            json_object_array_add(slots,item);
            put(item,"id",s.id);
            put(item,"name",s.name);
            put(item,"aux",s.aux);
            put(item,"aux_name",s.auxName);
            if (!s.modes.empty()) {
                auto* modes = json_object_new_array();
                json_object_object_add(item,"modes",modes);
                for (auto& mode : s.modes) json_object_array_add(modes,json_object_new_string(mode.c_str()));
            }
        }
    }
    auto temp = path()+".XXXXXX";
    int fd = mkstemp(temp.data());
    if (fd<0) return false;
    bool ok = json_object_to_fd(fd,doc.get(),JSON_C_TO_STRING_PRETTY)==0 && fsync(fd)==0;
    if (close(fd)==0 && ok && rename(temp.c_str(),path().c_str())==0) return true;
    unlink(temp.c_str());
    return false;
}

Dashboard Dashboard::automatic(const Groups& groups)
{
    Dashboard result;
    for (int g=0; g<Count; ++g) {
        auto& list = groups[g];
        for (size_t i=0; i<list.size() && result.pages.size()<128; i+=8) {
            Page page{labels[g]};
            for (size_t j=0; j<8 && i+j<list.size(); ++j) page.slots[j].id = list[i+j].id;
            result.pages.push_back(std::move(page));
        }
    }
    if (result.pages.empty()) result.pages.push_back(Page{"Home"});
    return result;
}
