#pragma once
#include "home.hpp"

struct Slot {
    std::string id, name, aux, auxName;
    std::vector<std::string> modes;
    bool operator==(const Slot&) const = default;
};
struct Page {
    std::string title;
    std::array<Slot,8> slots{};
    bool operator==(const Page&) const = default;
    bool empty() const;
};
using Pages = std::vector<Page>;
struct Dashboard {
    Pages pages;
    bool invalid = false;
    static Dashboard load();
    bool save() const;
    static Dashboard automatic(const Groups& groups);
};
const Entity* lookup(const Groups& groups, const std::string& id);
