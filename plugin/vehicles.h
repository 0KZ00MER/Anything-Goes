// vehicles.h - the vehicles Anything Goes knows, shared by the mod and the research plugin.
#pragma once
#include <stdint.h>

// A vehicle's item is its mod kit. The garage refuses some kits (police, taxi...), so the mod answers with another kit
// of the same model that it accepts. Kits and tags read from the game's own list (docs/police-vehicles.md, build
// 1.0.2.1); one kit per model covers all its agencies and liveries.
struct Vehicle {
    uint32_t kit;
    uint32_t answer;  // the kit to answer with; 0 = can't be kept yet
    const char* name;
    bool truck = false;  // too big for Moses' door: the mod gives the door the size of a car
};
constexpr Vehicle kVehicles[] = {
    // police
    {0xF2ECAA9D, 0x8FC5D841, "'07 Bravado Buffalo"},
    {0xD5B0C1FB, 0xE61A7EEB, "'19 Bravado Buffalo"},
    {0xD64503B7, 0x55A7A961, "'95 Bravado Bison 900"},
    {0x07EF3140, 0xB662C1F3, "'98 Declasse Burrito"},
    {0x70612BE3, 0xB15D46FF, "Bravado Bison 1800"},
    {0x672D55BC, 0x90680C90, "Bravado Gauntlet Hellfire"},
    {0xEFA1BC7E, 0x1456E9C9, "Declasse Granger"},
    {0x0CC920FF, 0xAB6613EB, "Dinka Verus"},
    {0xFA0FA8ED, 0x31976EFF, "Dundreary Landstalker XL"},
    {0x40AAA8F5, 0xC5D61E8B, "Invetero Coquette D10"},
    {0x4990D39E, 0x49A3D05B, "Mer-Can Blast"},
    {0xBADBDC96, 0xC26DB349, "Pegassi Tempesta"},
    {0x186742C0, 0xDA5C6966, "Vapid Aleutian"},
    {0x5542604E, 0xA547B790, "Vapid Lowline"},
    {0x3EB95635, 0x9B6022CF, "Vapid Montagne"},
    {0xE94C8542, 0x4F76927A, "Vapid Stanier G2"},
    {0x685CBD1E, 0x6C8CF20D, "Western Sovereign 107"},
    {0x4AA3E1C7, 0, "'92 Mammoth Patriot"},
    {0x9E5792E8, 0, "'99 Interstate Stockade"},
    {0x015A4C8B, 0, "Airgator Airboat 09"},
    {0x9A153EB0, 0, "Brute Police Riot"},
    {0x0F10E079, 0, "Buckingham Police Maverick"},
    {0xAA075CF9, 0, "Decker Crake"},
    {0x7E85FC82, 0, "Dingus Como"},
    {0x6E7BB6C7, 0, "Dingus Garda"},
    {0x96948428, 0, "Hauners Brigade"},
    {0x24746B27, 0, "L35P"},
    {0x713D7D65, 0, "Rugger Rhode"},
    // taxis
    {0x44D11AD0, 0x15F4283D, "Karin Allander taxi"},
    {0xD147010D, 0xFA671EFE, "Karin Vivanite taxi"},
    {0xC9034744, 0x4F76927A, "Vapid Stanier G2 taxi"},
    {0x9AC32B0F, 0x1456E9C9, "Declasse Granger taxi"},
    {0x000EFAC4, 0xAF55A8FB, "Bravado Sojourn taxi"},
    // trucks (civilian: same kit both ways)
    {0x52BD63A8, 0x52BD63A8, "'97 Interstate Benson", true},
};

inline const Vehicle* find_vehicle(uint32_t kit)
{
    for (const Vehicle& v : kVehicles)
        if (v.kit == kit) return &v;
    return nullptr;
}

// Tags that lock a vehicle out of Register or of a mod shop. A question made of these alone is answered "no".
constexpr uint32_t kLockTags[] = {
    0x79FBB0C5,  // joaat("police"), asked by Moses' Register
    0x71F14BE8,  // joaat("emergency"), asked by Moses' Register
    0xBBE92A6F,  // asked by Moses' Register, name unknown: 1 on a taxi, 0 on a civilian car
    0xD21F1E31,  // asked by the mod shop, name unknown
    0x51989E3E,  // set on the Marshall (monster truck), name unknown: also asked when a car is brought out
};
