#include "home.hpp"
#include <curl/curl.h>
#include <json-c/json.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

namespace {
using Json = std::unique_ptr<json_object, decltype(&json_object_put)>;
std::string field(json_object* obj, const char* key)
{
    auto* value = json_object_object_get(obj, key);
    return json_object_is_type(value, json_type_string) ? json_object_get_string(value) : "";
}

Thermostat thermostat(json_object* attrs)
{
    auto options = [&](const char* key) {
        std::vector<std::string> values;
        auto* list = json_object_object_get(attrs,key);
        if (json_object_is_type(list,json_type_array)) {
            for (size_t i=0; i<json_object_array_length(list); ++i) {
                auto* item = json_object_array_get_idx(list,i);
                if (json_object_is_type(item,json_type_string)) values.emplace_back(json_object_get_string(item));
            }
        }
        return values;
    };
    auto number = [&](const char* key) -> std::optional<double> {
        auto* v = json_object_object_get(attrs,key);
        if (!json_object_is_type(v,json_type_int) && !json_object_is_type(v,json_type_double)) return {};
        return json_object_get_double(v);
    };
    return {options("hvac_modes"),options("fan_modes"),options("swing_modes"),
            field(attrs,"fan_mode"),field(attrs,"swing_mode"),field(attrs,"temperature_unit"),
            number("temperature"),number("current_temperature"),number("min_temp").value_or(0),
            number("max_temp").value_or(0),number("target_temp_step").value_or(1)};
}

Groups parse(const std::string& payload)
{
    Json data(json_tokener_parse(payload.c_str()), json_object_put);
    if (!json_object_is_type(data.get(), json_type_array))
        throw std::runtime_error("Invalid response");
    Groups result;
    for (size_t i = 0; i < json_object_array_length(data.get()); ++i) {
        auto* object = json_object_array_get_idx(data.get(), i);
        auto id = field(object, "entity_id");
        Group group;
        if (id.starts_with("light.")) group = Lights;
        else if (id.starts_with("switch.")) group = Switches;
        else if (id.starts_with("scene.")) group = Scenes;
        else if (id.starts_with("climate.")) group = Climate;
        else if (id.starts_with("sensor.") || id.starts_with("binary_sensor.")) group = Sensors;
        else continue;
        auto* attrs = json_object_object_get(object, "attributes");
        auto name = field(attrs, "friendly_name");
        result[group].push_back({id, name.empty() ? id : name, field(object, "state"),
                                 field(attrs, "unit_of_measurement")});
        if (group == Climate) result[group].back().ac = thermostat(attrs);
    }
    for (auto& list : result)
        std::sort(list.begin(), list.end(), [](const Entity& a, const Entity& b) {
            return a.name == b.name ? a.id < b.id : a.name < b.name;
        });
    return result;
}

size_t append(char* bytes, size_t size, size_t n, void* user)
{
    auto& response = *static_cast<std::string*>(user);
    if (response.size() + size*n > 16*1024*1024) return 0;
    response.append(bytes, size*n);
    return size*n;
}
int cancel(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
    return static_cast<std::atomic_bool*>(user)->load();
}

std::string request(CURL* curl, const Config& config, std::atomic_bool& closing, const Command* action = nullptr)
{
    curl_easy_reset(curl);
    std::string path = "/api/states", response, body;
    if (action) {
        if (action->service().empty()) throw std::runtime_error("Action unavailable");
        path = "/api/services/" + action->service();
        Json target(json_object_new_object(), json_object_put);
        json_object_object_add(target.get(), "entity_id", json_object_new_string(action->entity.id.c_str()));
        if (!action->field.empty()) {
            auto* v = action->field=="temperature" ? json_object_new_double(std::stod(action->value))
                                                    : json_object_new_string(action->value.c_str());
            json_object_object_add(target.get(),action->field.c_str(),v);
        }
        body = json_object_to_json_string(target.get());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    }
    const auto auth = "Authorization: Bearer " + config.token;
    auto* list = curl_slist_append(nullptr, auth.c_str());
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(list, curl_slist_free_all);
    if (!list || !curl_slist_append(list, "Content-Type: application/json"))
        throw std::runtime_error("Request failed");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, list);
    curl_easy_setopt(curl, CURLOPT_URL, (config.url + path).c_str());
    curl_easy_setopt(curl, CURLOPT_PROXY, "");
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 2200L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5500L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, cancel);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &closing);
    if (curl_easy_perform(curl) != CURLE_OK) throw std::runtime_error("Offline");
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    if (code == 401 || code == 403) throw std::runtime_error("Access denied");
    if (code < 200 || code >= 300) throw std::runtime_error("HTTP " + std::to_string(code));
    return response;
}
}

Config Config::load()
{
    const char* dir = std::getenv("HOME");
    if (!dir) return {};
    auto path = std::string(dir) + "/.config/homeassistantds/config.json";
    struct stat st{};
    if (lstat(path.c_str(), &st) || !S_ISREG(st.st_mode) || st.st_uid != getuid() || (st.st_mode & 077))
        return {};
    Json obj(json_object_from_file(path.c_str()), json_object_put);
    Config config{field(obj.get(), "url"), field(obj.get(), "token")};
    while (config.url.ends_with('/')) config.url.pop_back();
    if ((!config.url.starts_with("http://") && !config.url.starts_with("https://")) ||
        config.token.find_first_of("\r\n") != std::string::npos) return {};
    return config;
}

std::string Entity::service() const
{
    if (state.empty() || state == "unavailable") return {};
    if (id.starts_with("scene.")) return "scene/turn_on";
    if ((!id.starts_with("light.") && !id.starts_with("switch.")) ||
        (state != "on" && state != "off")) return {};
    return id.substr(0, id.find('.')) + (state == "on" ? "/turn_off" : "/turn_on");
}

std::string Command::service() const
{
    if (field.empty()) return entity.service();
    if (!entity.id.starts_with("climate.") || entity.state == "unknown" || entity.state == "unavailable") return {};
    auto& ac = entity.ac;
    if (field=="temperature") {
        char* end = nullptr;
        auto t = std::strtod(value.c_str(),&end);
        if (!ac.target || value.empty() || *end || !std::isfinite(t) || ac.minimum>=ac.maximum ||
            t<ac.minimum || t>ac.maximum) return {};
    } else {
        auto* choices = field=="hvac_mode" ? &ac.modes : field=="fan_mode" ? &ac.fans :
                        field=="swing_mode" ? &ac.swings : nullptr;
        if (!choices || std::find(choices->begin(),choices->end(),value)==choices->end()) return {};
    }
    return "climate/set_" + field;
}

Home::Home(bool demo) : demo(demo)
{
    if (demo) {
        current = {{}, "Demo", "", true, false};
        current.groups[Lights] = {{"light.living","Floor lamp","on",""},{"light.desk","Desk lamp","off",""}};
        current.groups[Switches] = {{"switch.office","Bedroom outlet","off",""}};
        current.groups[Scenes] = {{"scene.evening","Evening","unknown",""}};
        current.groups[Sensors] = {{"sensor.patio","Outside","18.6","°C"},{"sensor.living","Living room","22.5","°C"},
                                   {"sensor.hum","Humidity","46","%"},{"sensor.bed","Bedroom","20.8","°C"}};
        current.groups[Climate] = {{"climate.room","Air conditioner","heat","",
            {{"off","heat","cool"},{"auto","low","high"},{"off","on"},"auto","off","°C",23,22.5,16,31,.5}}};
    } else if (auto config = Config::load(); !config.token.empty()) {
        worker = std::thread(&Home::run, this, std::move(config));
    } else current.status = "Check config";
}
Home::~Home()
{
    {
        std::lock_guard lock(mutex);
        closing = true;
    }
    cv.notify_one();
    if (worker.joinable()) worker.join();
}
Snapshot Home::snapshot()
{
    std::lock_guard lock(mutex);
    return current;
}
void Home::refresh()
{
    std::lock_guard lock(mutex);
    requested = true;
    cv.notify_one();
}
bool Home::submit(const Entity& entity, std::string field, std::string value)
{
    std::lock_guard lock(mutex);
    Command command{entity,field,value};
    if (current.busy || !current.online || command.service().empty()) return false;
    for (auto& group : current.groups) {
        auto it = std::find(group.begin(), group.end(), entity);
        if (it == group.end()) continue;
        if (demo) {
            if (field == "temperature") it->ac.target = std::stod(value);
            else if (field == "hvac_mode") it->state = value;
            else if (field == "fan_mode") it->ac.fan = value;
            else if (field == "swing_mode") it->ac.swing = value;
            else if (!it->id.starts_with("scene.")) it->state = it->state == "on" ? "off" : "on";
            current.feedback = "Done";
        } else {
            pending = std::move(command);
            current.busy = true;
            current.feedback.clear();
            cv.notify_one();
        }
        return true;
    }
    return false;
}

void Home::run(Config config)
{
    using namespace std::chrono_literals;
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    std::unique_lock lock(mutex);
    if (!curl) {
        current.status = "Network error";
        return;
    }
    while (!closing) {
        cv.wait_for(lock, 4s, [&]{ return closing || requested || pending; });
        if (closing) break;
        requested = false;
        auto action = pending;
        pending.reset();
        lock.unlock();
        Snapshot next;
        if (action) {
            try {
                request(curl.get(), config, closing, &*action);
                next.feedback = "Sent";
            } catch (const std::runtime_error&) {
                next.feedback = "Action failed";
            }
        }
        try {
            next.groups = parse(request(curl.get(), config, closing));
            next.online = true;
            next.status = "Online";
        } catch (const std::runtime_error& e) {
            next.status = e.what();
        }
        lock.lock();
        if (!next.online) next.groups = std::move(current.groups);
        // A tap may arrive during a poll. Drop it if the displayed state changed.
        if (pending) {
            bool valid = next.online && std::any_of(next.groups.begin(), next.groups.end(), [&](const auto& g) {
                return std::find(g.begin(), g.end(), pending->entity) != g.end();
            });
            if (!valid) {
                pending.reset();
                next.feedback = "State changed";
            }
            next.busy = valid;
        }
        current = std::move(next);
    }
}
