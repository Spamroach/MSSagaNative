#pragma once
#include <filesystem>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

inline bool moonArk(unsigned area) { return area>=17953 && area<=17979 && (area&1); }

struct FieldInventory {
    // Closed/open subset of event banks 0x60..0x62, indexed by ID - 2000.
    std::array<uint8_t,96> flags{};
    std::array<uint8_t,983> items{};
    bool opened(unsigned id) const { return (flags.at((id-2000)/8) & (1u<<((id-2000)%8)))!=0; }
    bool collect(unsigned id,unsigned item,unsigned count) {
        if(opened(id) || !count || count>99u-items.at(item)) return false;
        items[item]+=uint8_t(count);
        flags.at((id-2000)/8)|=uint8_t(1u<<((id-2000)%8));
        return true;
    }
    bool operator==(const FieldInventory&) const = default;
};
struct Story {
    uint16_t stage=1,hp=0,experience=0,credits=200,companion=0xffff;
    // A/B checkpoints end before these fields. A missing companion HP means full.
    uint16_t fritzHp=0xffff, fritzExp{}, fritzUpgrade{}, reserve{};
    std::array<uint16_t,2> owner{}; // Machine Gun, Iron Axe. 0 = bag, 1 = GM, 2 = Zaku I.
    static constexpr unsigned weapon[2]{478,550};
    bool operator==(const Story&) const = default;
};
static_assert(sizeof(Story)==22 && offsetof(Story,fritzHp)==10);
struct Checkpoint {
    std::string pilot;
    float x, y, z, yaw, facing;
    unsigned area = 3;
    float pitch = -.34f, distance = 25.5f;
    bool mapCamera = false;
    FieldInventory inventory{};
    bool fullStock=false;
    uint8_t durability{};
    Story story{};
    bool operator==(const Checkpoint&) const = default;
};

class SaveSlot {
    std::filesystem::path file;
    bool temporary;
public:
    explicit SaveSlot(bool smoke);
    ~SaveSlot();
    SaveSlot(const SaveSlot&) = delete;
    SaveSlot& operator=(const SaveSlot&) = delete;
    std::optional<Checkpoint> read(std::string& status) const;
    bool write(const Checkpoint& save) const;
    void test_storage() const;
};
