#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

enum Group { Lights, Switches, Scenes, Sensors, Climate, Count };
inline constexpr const char* labels[] = {"Lights", "Switches", "Scenes", "Sensors", "Climate"};
struct Thermostat {
    std::vector<std::string> modes, fans, swings;
    std::string fan, swing, unit;
    std::optional<double> target, room;
    double minimum = 0, maximum = 0, step = 1;
    bool operator==(const Thermostat&) const = default;
};
struct Entity {
    std::string id, name, state, unit;
    Thermostat ac{};
    bool operator==(const Entity&) const = default;
    std::string service() const;
};
struct Command {
    Entity entity;
    std::string field, value;
    std::string service() const;
};
using Groups = std::array<std::vector<Entity>, Count>;
struct Config {
    std::string url, token;
    static Config load();
};
struct Snapshot {
    Groups groups;
    std::string status = "Connecting", feedback;
    bool online = false, busy = false;
    bool operator==(const Snapshot&) const = default;
};

class Home {
public:
    explicit Home(bool demo);
    ~Home();
    bool submit(const Entity& entity, std::string field = {}, std::string value = {});
    Snapshot snapshot();
    void refresh();

private:
    std::mutex mutex;
    std::condition_variable cv;
    Snapshot current;
    std::optional<Command> pending;
    bool requested = true, demo;
    std::atomic_bool closing = false;
    std::thread worker;
    void run(Config config);
};
