#include <iostream>
#include <fstream>
#include <cstdlib>
#include <string>
#include <random>
#include <algorithm>
#include <cmath>
#include "json.hpp"

using json = nlohmann::json;

int rollD6(std::mt19937& gen) {
    std::uniform_int_distribution<> d6(1, 6);
    return d6(gen);
}

// Find cover value at specific grid coordinates
int getCoverAt(const json& tiles, int x, int z) {
    for (const auto& t : tiles) {
        if (t["x"] == x && t["z"] == z) {
            return t["cover"];
        }
    }
    return 0;
}

// Check if a tile is blocked by tall gothic ruins
bool isBlocked(const json& tiles, int x, int z) {
    for (const auto& t : tiles) {
        if (t["x"] == x && t["z"] == z && t["terrain"] == "gothic_ruin") {
            return true;
        }
    }
    return false;
}

int main() {
    std::ifstream inFile("world.json");
    if (!inFile.is_open()) {
        std::cerr << "Error: Could not open world.json\n";
        return 1;
    }
    json world;
    inFile >> world;
    inFile.close();

    const char* userEnv = std::getenv("PLAYER_NAME");
    const char* titleEnv = std::getenv("ISSUE_TITLE");
    std::string user = userEnv ? userEnv : "Neophyte";
    std::string title = titleEnv ? titleEnv : "";

    std::random_device rd;
    std::mt19937 gen(rd());

    // Deploy new player onto a starting edge tile if not yet on the board
    if (!world["units"].contains(user)) {
        std::uniform_int_distribution<> spawnX(0, 7);
        int sx = spawnX(gen);
        int sz = 7; // South deployment zone
        world["units"][user] = {
            {"hp", 100},
            {"x", sx},
            {"z", sz},
            {"kills", 0}
        };
    }

    auto& unit = world["units"][user];
    auto& boss = world["boss"];
    const auto& tiles = world["map"]["tiles"];
    std::string msg;

    // 1. MOVEMENT COMMAND: "ORDER: MOVE X,Z"
    if (title.find("MOVE") != std::string::npos) {
        size_t commaPos = title.find(',');
        size_t spacePos = title.find_last_of(' ', commaPos);

        if (commaPos != std::string::npos && spacePos != std::string::npos) {
            int targetX = std::stoi(title.substr(spacePos + 1, commaPos - spacePos - 1));
            int targetZ = std::stoi(title.substr(commaPos + 1));

            int curX = unit["x"];
            int curZ = unit["z"];
            int dist = std::abs(targetX - curX) + std::abs(targetZ - curZ);

            if (targetX < 0 || targetX > 7 || targetZ < 0 || targetZ > 7) {
                msg = "⚠️ " + user + " attempted to march out of sector bounds!";
            } else if (isBlocked(tiles, targetX, targetZ)) {
                msg = "🧱 " + user + "'s path to (" + std::to_string(targetX) + "," + std::to_string(targetZ) + ") is blocked by Gothic Ruins!";
            } else if (dist > 3) {
                msg = "🥾 " + user + " cannot advance " + std::to_string(dist) + " tiles in one turn (Max 3).";
            } else {
                unit["x"] = targetX;
                unit["z"] = targetZ;
                int cover = getCoverAt(tiles, targetX, targetZ);
                std::string coverText = (cover > 0) ? " [In Cover +" + std::to_string(cover) + "]" : "";
                msg = "🥾 " + user + " advanced to (" + std::to_string(targetX) + "," + std::to_string(targetZ) + ")" + coverText + ".";
            }
        }
    }
    // 2. BOLTER FIRE: "ORDER: BOLTER"
    else if (title.find("BOLTER") != std::string::npos && boss["hp"] > 0) {
        int hits = 0;
        for (int i = 0; i < 4; ++i) {
            if (rollD6(gen) >= 3) hits++; // Ballistic Skill 3+
        }
        int dmg = hits * 15;
        boss["hp"] = std::max(0, boss["hp"].get<int>() - dmg);
        msg = "🔥 " + user + " unleashed Heavy Bolter salvo (" + std::to_string(hits) + "/4 hits) for " + std::to_string(dmg) + " DMG!";
    }
    // 3. PLASMA OVERCHARGE: "ORDER: PLASMA"
    else if (title.find("PLASMA") != std::string::npos && boss["hp"] > 0) {
        int roll = rollD6(gen);
        if (roll == 1) {
            int pHp = std::max(0, unit["hp"].get<int>() - 35);
            unit["hp"] = pHp;
            msg = "☢️ " + user + "'s Plasma Core OVERHEATED (Rolled 1)! Suffered 35 mortal wounds!";
        } else {
            int dmg = 65;
            boss["hp"] = std::max(0, boss["hp"].get<int>() - dmg);
            msg = "⚡ " + user + " fired Supercharged Plasma for " + std::to_string(dmg) + " DMG!";
        }
    }
    // 4. DEPLOYMENT / HOLD POSITION
    else {
        msg = "🛡️ " + user + " deployed to Sector IV at (" + std::to_string(unit["x"].get<int>()) + "," + std::to_string(unit["z"].get<int>()) + ").";
    }

    // Boss Counter-Fire if still alive (reduced by player's terrain cover)
    if (boss["hp"] > 0 && (title.find("BOLTER") != std::string::npos || title.find("PLASMA") != std::string::npos)) {
        if (rollD6(gen) >= 4) {
            int coverBonus = getCoverAt(tiles, unit["x"], unit["z"]) * 5;
            int warpDmg = std::max(5, 20 - coverBonus);
            unit["hp"] = std::max(0, unit["hp"].get<int>() - warpDmg);
            msg += " Obelisk retaliated with Warp Lightning (" + std::to_string(warpDmg) + " DMG)!";
        }
    }

    // Update turn counter and 3D boss corruption ratio
    world["turn"] = world["turn"].get<int>() + 1;
    int bHp = boss["hp"];
    int bMax = boss["maxHp"];
    boss["damageRatio"] = 1.0 - (static_cast<double>(bHp) / bMax);

    // Prepend message to vox log (keep latest 7 entries)
    world["log"].insert(world["log"].begin(), msg);
    if (world["log"].size() > 7) {
        world["log"].erase(world["log"].begin() + 7, world["log"].end());
    }

    std::ofstream outFile("world.json");
    outFile << world.dump(2);
    outFile.close();

    return 0;
}
