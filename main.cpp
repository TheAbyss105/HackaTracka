#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <filesystem>
#include <sstream>
#include <memory>
#include <array>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <regex>
#include <cstdint>
#include <algorithm>
#include <map>
#include <set>

namespace fs = std::filesystem;

struct LeetifyStats {
    float preaim = -1.0f;
    float reaction_time_ms = -1.0f;
    float accuracy_head = -1.0f;
    float accuracy_enemy_spotted = -1.0f;
    float spray_accuracy = -1.0f;
    float counter_strafing = -1.0f;
    bool found = false;
};

// Execute shell command and return string output
std::string exec_command(const char* cmd) {
    std::array<char, 256> buffer;
    std::string result;
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);
    if (!pipe) return "";
    while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
        result += buffer.data();
    }
    return result;
}

// Check if CS2 is running
bool is_cs2_running() {
    return system("pgrep -x cs2 > /dev/null 2>&1") == 0;
}

// Convert SteamID3 ([U:1:X]), SteamID2, or raw ID to SteamID64
std::string normalize_to_steam64(const std::string& input_id) {
    const uint64_t base64 = 76561197960265728ULL;

    if (input_id.length() == 17 && std::all_of(input_id.begin(), input_id.end(), ::isdigit)) {
        return input_id;
    }

    std::smatch match;
    std::regex u_regex(R"(\[U:1:(\d+)\])");
    if (std::regex_search(input_id, match, u_regex)) {
        return std::to_string(base64 + std::stoull(match[1].str()));
    }

    std::regex steam_regex(R"(STEAM_\d+:(\d+):(\d+))");
    if (std::regex_search(input_id, match, steam_regex)) {
        uint64_t y = std::stoull(match[1].str());
        uint64_t z = std::stoull(match[2].str());
        return std::to_string(base64 + (z * 2) + y);
    }

    return "";
}

// Check for leetify_key.txt or ask user on first launch
std::string get_leetify_key() {
    const std::string key_file = "leetify_key.txt";
    std::string key = "";

    if (fs::exists(key_file)) {
        std::ifstream infile(key_file);
        std::getline(infile, key);
        infile.close();

        key.erase(0, key.find_first_not_of(" \t\r\n"));
        key.erase(key.find_last_not_of(" \t\r\n") + 1);

        if (!key.empty()) {
            std::cout << "[INFO] Loaded Leetify API Key from " << key_file << "\n";
            return key;
        }
    }

    std::cout << "\n=======================================================\n";
    std::cout << "[SETUP] Leetify API Key not found!\n";
    std::cout << "Please enter your Leetify key (e.g. 75e72dde-6d37-4c8c-9e24-0f6acb1e29d4):\n";
    std::cout << "> ";
    std::cin >> key;

    std::ofstream outfile(key_file);
    outfile << key << "\n";
    outfile.close();

    std::cout << "[SUCCESS] Saved key to " << key_file << "\n";
    std::cout << "=======================================================\n\n";

    return key;
}

// Queries Leetify Public API using system curl and _leetify_key header
LeetifyStats fetch_leetify_stats(const std::string& steam64, const std::string& api_key) {
    LeetifyStats stats;
    if (steam64.empty() || api_key.empty()) return stats;

    std::string cmd = "curl -s -H \"_leetify_key: " + api_key + "\" \"https://api-public.cs-prod.leetify.com/v3/profile?steamId=" + steam64 + "\"";
    std::string json_response = exec_command(cmd.c_str());

    if (json_response.empty() || json_response.find("Unauthorized") != std::string::npos) {
        return stats;
    }

    auto extract_float = [&](const std::string& key) -> float {
        std::regex key_regex("\"" + key + "\":\\s*([0-9\\.]+)");
        std::smatch m;
        if (std::regex_search(json_response, m, key_regex)) {
            try { return std::stof(m[1].str()); } catch (...) { return -1.0f; }
        }
        return -1.0f;
    };

    stats.preaim = extract_float("preaim");
    stats.reaction_time_ms = extract_float("reaction_time_ms");
    stats.accuracy_head = extract_float("accuracy_head");
    stats.accuracy_enemy_spotted = extract_float("accuracy_enemy_spotted");
    stats.spray_accuracy = extract_float("spray_accuracy");
    stats.counter_strafing = extract_float("counter_strafing_good_shots_ratio");
    stats.found = true;

    return stats;
}

// Finds CS2 installation directory
std::string scan_for_cs2() {
    const char* find_cmd = "find / -name cs2.sh -not \\( -path \"/proc/*\" -o -path \"/sys/*\" -o -path \"/dev/*\" -o -path \"/run/*\" \\) 2>/dev/null";
    
    std::cout << "[INFO] Searching system for CS2 installation...\n";
    std::stringstream ss(exec_command(find_cmd));
    std::string line;

    while (std::getline(ss, line)) {
        if (line.empty()) continue;

        fs::path cs2_sh_path(line);
        fs::path game_dir = cs2_sh_path.parent_path();
        fs::path binary_path = game_dir / "bin" / "linuxsteamrt64" / "cs2";
        if (fs::exists(binary_path)) {
            return game_dir.string();
        }
    }
    return "";
}

// Binds F9 to run both status and voice_show_mute
void setup_cs2_configs(const std::string& cs2_game_path) {
    fs::path cfg_dir = fs::path(cs2_game_path) / "csgo" / "cfg";
    if (!fs::exists(cfg_dir)) {
        fs::create_directories(cfg_dir);
    }

    fs::path tracker_cfg_path = cfg_dir / "tracker.cfg";
    std::ofstream tracker_out(tracker_cfg_path);
    if (tracker_out.is_open()) {
        tracker_out << "// CS2 Hacker Tracker Config\n";
        tracker_out << "bind \"F9\" \"status; voice_show_mute\"\n";
        tracker_out.close();
        std::cout << "[SUCCESS] Configured tracker.cfg (F9 bound to status; voice_show_mute)\n";
    }

    fs::path autoexec_path = cfg_dir / "autoexec.cfg";
    bool already_hooked = false;

    if (fs::exists(autoexec_path)) {
        std::ifstream autoexec_in(autoexec_path);
        std::string line;
        while (std::getline(autoexec_in, line)) {
            if (line.find("exec tracker.cfg") != std::string::npos) {
                already_hooked = true;
                break;
            }
        }
        autoexec_in.close();
    }

    if (!already_hooked) {
        std::ofstream autoexec_out(autoexec_path, std::ios::app);
        if (autoexec_out.is_open()) {
            autoexec_out << "\n// CS2 Hacker Tracker Hook\nexec tracker.cfg\n";
            autoexec_out.close();
            std::cout << "[SUCCESS] Hooked autoexec.cfg\n";
        }
    }
}

// Tails console.log and processes players when F9 is pressed
void monitor_console_log(const fs::path& log_path, const std::string& api_key) {
    while (!fs::exists(log_path)) {
        std::cout << "[WAIT] Waiting for console.log...\r" << std::flush;
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    std::cout << "\n[ACTIVE] Listening for F9 in-game triggers...\n\n";

    std::ifstream log_file(log_path);
    if (!log_file.is_open()) {
        std::cerr << "[ERROR] Failed to open console.log for reading.\n";
        return;
    }

    log_file.seekg(0, std::ios::end);

    // Regex 1: Matches standard status player names (# [Client] ... 'Name')
    std::regex client_player_regex(R"(#?\s*\[Client\]\s*\d+\s+[\d:]+\s+\d+\s+\d+\s+\w+\s+\d+\s+['"]([^'"]+)['"])");
    
    // Regex 2: Matches voice_show_mute or custom server SteamID outputs ('Name' [U:1:12345678])
    std::regex steamid_player_regex(R"(['"]([^'"]+)['"]\s+.*?(\[U:\d+:\d+\]|STEAM_\d+:\d+:\d+|\d{17}))");

    std::string line;
    std::map<std::string, std::string> detected_players; // Name -> SteamID
    auto last_detection_time = std::chrono::steady_clock::now();
    bool collecting = false;

    while (true) {
        if (std::getline(log_file, line)) {
            std::smatch match;

            // Check for voice_show_mute / SteamID pattern first
            if (std::regex_search(line, match, steamid_player_regex)) {
                std::string name = match[1].str();
                std::string raw_id = match[2].str();
                std::string steam64 = normalize_to_steam64(raw_id);

                if (!name.empty()) {
                    detected_players[name] = steam64;
                    collecting = true;
                    last_detection_time = std::chrono::steady_clock::now();
                }
            } 
            // Fallback: Check for standard status player name pattern
            else if (std::regex_search(line, match, client_player_regex)) {
                std::string name = match[1].str();
                if (!name.empty()) {
                    if (detected_players.find(name) == detected_players.end()) {
                        detected_players[name] = ""; // Name found, waiting for SteamID match from voice_show_mute
                    }
                    collecting = true;
                    last_detection_time = std::chrono::steady_clock::now();
                }
            }
        } else {
            // Once log lines pause for > 400ms, process the detected lobby
            if (collecting && std::chrono::duration_cast<std::chrono::milliseconds>(
                                  std::chrono::steady_clock::now() - last_detection_time).count() > 400) {

                std::cout << "\n========================== [ MATCH PLAYER LEETIFY STATS ] ==========================\n";
                int count = 1;
                for (const auto& [name, steam64] : detected_players) {
                    std::cout << "[" << count++ << "] " << name;
                    if (!steam64.empty()) {
                        std::cout << " (" << steam64 << ")";
                    }
                    std::cout << "\n";

                    if (!steam64.empty()) {
                        LeetifyStats stats = fetch_leetify_stats(steam64, api_key);
                        if (stats.found && stats.reaction_time_ms > 0) {
                            std::cout << "    ↳ Preaim Placement  : " << stats.preaim << "°\n";
                            std::cout << "    ↳ Reaction Time     : " << stats.reaction_time_ms << " ms\n";
                            std::cout << "    ↳ Head Accuracy     : " << (stats.accuracy_head * 100.0f) << "%\n";
                            std::cout << "    ↳ Enemy Spotted Acc : " << (stats.accuracy_enemy_spotted * 100.0f) << "%\n";
                            std::cout << "    ↳ Spray Accuracy    : " << (stats.spray_accuracy * 100.0f) << "%\n";
                            std::cout << "    ↳ Counter-Strafing  : " << (stats.counter_strafing * 100.0f) << "%\n";

                            // Flag suspicious parameters
                            if (stats.preaim > 0 && stats.preaim < 5.0f) {
                                std::cout << "    [!] SUSPECT: Unnaturally low crosshair placement angle (" << stats.preaim << "°)\n";
                            }
                            if (stats.reaction_time_ms > 0 && stats.reaction_time_ms < 300.0f) {
                                std::cout << "    [!] SUSPECT: Extremely fast reaction time (" << stats.reaction_time_ms << " ms)\n";
                            }
                        } else {
                            std::cout << "    ↳ [Leetify] No public profile data found for this player.\n";
                        }
                    } else {
                        std::cout << "    ↳ [Server Restriction] SteamID hidden by Valve server.\n";
                    }
                    std::cout << "------------------------------------------------------------------------------------\n";
                }
                std::cout << "====================================================================================\n\n";

                detected_players.clear();
                collecting = false;
            }

            log_file.clear();
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
    }
}

int main() {
    const std::string config_file = "cs2_tracker_config.txt";
    std::string cs2_game_path = "";

    std::string leetify_key = get_leetify_key();

    if (fs::exists(config_file)) {
        std::ifstream infile(config_file);
        std::getline(infile, cs2_game_path);
        infile.close();

        if (!cs2_game_path.empty() && fs::exists(fs::path(cs2_game_path) / "bin" / "linuxsteamrt64" / "cs2")) {
            std::cout << "[INFO] Loaded cached CS2 path: " << cs2_game_path << "\n";
        } else {
            cs2_game_path = "";
        }
    }

    if (cs2_game_path.empty()) {
        cs2_game_path = scan_for_cs2();
        if (cs2_game_path.empty()) {
            std::cerr << "[ERROR] Could not locate CS2 on this system.\n";
            return 1;
        }

        std::ofstream outfile(config_file);
        outfile << cs2_game_path << "\n";
        outfile.close();
        std::cout << "[SUCCESS] Saved CS2 path to cache.\n";
    }

    setup_cs2_configs(cs2_game_path);

    if (is_cs2_running()) {
        std::cout << "\n[!] CS2 is currently running.\n";
        std::cout << "    [1] Relaunch CS2 automatically with console logging (-condebug)\n";
        std::cout << "    [2] Continue (I manually added -condebug to Steam launch options)\n";
        std::cout << "Select option (1/2): ";
        
        int choice = 0;
        std::cin >> choice;

        if (choice == 1) {
            std::cout << "[WAIT] Please exit CS2 so it can be relaunched...\n";
            while (is_cs2_running()) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
            }
            std::cout << "[INFO] CS2 closed. Relaunching with -condebug...\n";
            system("steam -applaunch 730 -condebug &");
        }
    } else {
        std::cout << "\n[?] CS2 is not currently running.\n";
        std::cout << "    [1] Launch CS2 automatically with -condebug\n";
        std::cout << "    [2] Skip launch\n";
        std::cout << "Select option (1/2): ";

        int choice = 0;
        std::cin >> choice;

        if (choice == 1) {
            system("steam -applaunch 730 -condebug &");
        }
    }

    fs::path log_file = fs::path(cs2_game_path) / "csgo" / "console.log";
    std::cout << "\n=======================================================\n";
    std::cout << "[TARGET LOG] App is monitoring: " << log_file.string() << "\n";
    std::cout << "[INSTRUCTION] Press [F9] in-game to trigger player scan!\n";
    std::cout << "=======================================================\n";

    monitor_console_log(log_file, leetify_key);

    return 0;
}