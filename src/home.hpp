#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

enum Group { Lights, Switches, Scenes, Sensors, Count };
inline constexpr const char* labels[] = {"Lights", "Switches", "Scenes", "Sensors"};
struct Entity {
    std::string id, name, state, unit;
    bool operator==(const Entity&) const = default;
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
    bool submit(const Entity& entity);
    Snapshot snapshot();
    void refresh();

private:
    std::mutex mutex;
    std::condition_variable cv;
    Snapshot current;
    std::optional<Entity> pending;
    bool requested = true, demo;
    std::atomic_bool closing = false;
    std::thread worker;
    void run(Config config);
};
