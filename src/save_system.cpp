#include "save_system.hpp"

#include <sys/stat.h>

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace saeko {

namespace {

constexpr const char* kValidLanguages[5] = {"ja", "en", "ko", "zh-cn", "zh-tw"};

int clamp_vol_10(int v) {
    if (v < 0) return 0;
    if (v > 10) return 10;
    return v;
}

bool is_valid_language(const std::string& lang) {
    for (const char* valid : kValidLanguages) {
        if (lang == valid) {
            return true;
        }
    }
    return false;
}

std::string json_escape(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 8);
    for (unsigned char c : raw) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c >= 0x20) {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

bool read_file_to_string(const char* path, std::string& out_content) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        return false;
    }
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long size = std::ftell(f);
    if (size < 0 || size > 4 * 1024 * 1024) {
        std::fclose(f);
        return false;
    }
    std::rewind(f);

    out_content.resize(static_cast<std::size_t>(size));
    if (size > 0) {
        const std::size_t read_bytes =
            std::fread(&out_content[0], 1, static_cast<std::size_t>(size), f);
        out_content.resize(read_bytes);
    }
    std::fclose(f);
    return !out_content.empty();
}

void skip_ws(const std::string& s, std::size_t& pos) {
    while (pos < s.size() &&
           (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) {
        ++pos;
    }
}

bool parse_json_string_at(const std::string& s, std::size_t& pos, std::string& out) {
    skip_ws(s, pos);
    if (pos >= s.size() || s[pos] != '"') {
        return false;
    }
    ++pos;
    out.clear();
    while (pos < s.size()) {
        const char c = s[pos++];
        if (c == '"') {
            return true;
        }
        if (c == '\\' && pos < s.size()) {
            const char esc = s[pos++];
            switch (esc) {
                case '"':  out.push_back('"');  break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/');  break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                default:   out.push_back(esc);  break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

bool parse_json_int_at(const std::string& s, std::size_t& pos, int& out) {
    skip_ws(s, pos);
    if (pos >= s.size()) {
        return false;
    }
    const char* start = s.c_str() + pos;
    char* endptr = nullptr;
    const long val = std::strtol(start, &endptr, 10);
    if (endptr == start) {
        return false;
    }
    pos = static_cast<std::size_t>(endptr - s.c_str());
    out = static_cast<int>(val);
    return true;
}

bool parse_json_bool_at(const std::string& s, std::size_t& pos, bool& out) {
    skip_ws(s, pos);
    if (s.compare(pos, 4, "true") == 0) {
        pos += 4;
        out = true;
        return true;
    }
    if (s.compare(pos, 5, "false") == 0) {
        pos += 5;
        out = false;
        return true;
    }
    return false;
}

bool find_field_value_pos(const std::string& json, const char* field, std::size_t& out_pos) {
    const std::string key = std::string("\"") + field + "\"";
    std::size_t idx = json.find(key);
    while (idx != std::string::npos) {
        std::size_t p = idx + key.size();
        skip_ws(json, p);
        if (p < json.size() && json[p] == ':') {
            ++p;
            skip_ws(json, p);
            out_pos = p;
            return true;
        }
        idx = json.find(key, idx + key.size());
    }
    return false;
}

bool read_string_field(const std::string& json, const char* field, std::string& out) {
    std::size_t pos = 0;
    if (!find_field_value_pos(json, field, pos)) {
        return false;
    }
    return parse_json_string_at(json, pos, out);
}

bool read_int_field(const std::string& json, const char* field, int& out) {
    std::size_t pos = 0;
    if (!find_field_value_pos(json, field, pos)) {
        return false;
    }
    return parse_json_int_at(json, pos, out);
}

bool read_bool_field(const std::string& json, const char* field, bool& out) {
    std::size_t pos = 0;
    if (!find_field_value_pos(json, field, pos)) {
        return false;
    }
    return parse_json_bool_at(json, pos, out);
}

void read_string_set_field(const std::string& json,
                           const char* field,
                           std::unordered_set<std::string>& out_set) {
    std::size_t pos = 0;
    if (!find_field_value_pos(json, field, pos) || pos >= json.size() || json[pos] != '[') {
        return;
    }
    out_set.clear();
    ++pos;
    while (pos < json.size()) {
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == ']') {
            break;
        }
        std::string item;
        if (!parse_json_string_at(json, pos, item)) {
            break;
        }
        out_set.insert(item);
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == ',') {
            ++pos;
        }
    }
}

void read_int_map_field(const std::string& json,
                        const char* field,
                        std::unordered_map<std::string, int>& out_map) {
    std::size_t pos = 0;
    if (!find_field_value_pos(json, field, pos) || pos >= json.size() || json[pos] != '{') {
        return;
    }
    out_map.clear();
    ++pos;
    while (pos < json.size()) {
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == '}') {
            break;
        }
        std::string key;
        if (!parse_json_string_at(json, pos, key)) {
            break;
        }
        skip_ws(json, pos);
        if (pos >= json.size() || json[pos] != ':') {
            break;
        }
        ++pos;
        int val = 0;
        if (!parse_json_int_at(json, pos, val)) {
            break;
        }
        out_map[key] = val;
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == ',') {
            ++pos;
        }
    }
}

void read_bool_map_field(const std::string& json,
                         const char* field,
                         std::unordered_map<std::string, bool>& out_map) {
    std::size_t pos = 0;
    if (!find_field_value_pos(json, field, pos) || pos >= json.size() || json[pos] != '{') {
        return;
    }
    out_map.clear();
    ++pos;
    while (pos < json.size()) {
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == '}') {
            break;
        }
        std::string key;
        if (!parse_json_string_at(json, pos, key)) {
            break;
        }
        skip_ws(json, pos);
        if (pos >= json.size() || json[pos] != ':') {
            break;
        }
        ++pos;
        bool val = false;
        if (!parse_json_bool_at(json, pos, val)) {
            break;
        }
        out_map[key] = val;
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == ',') {
            ++pos;
        }
    }
}

void read_string_map_field(const std::string& json,
                           const char* field,
                           std::unordered_map<std::string, std::string>& out_map) {
    std::size_t pos = 0;
    if (!find_field_value_pos(json, field, pos) || pos >= json.size() || json[pos] != '{') {
        return;
    }
    out_map.clear();
    ++pos;
    while (pos < json.size()) {
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == '}') {
            break;
        }
        std::string key;
        if (!parse_json_string_at(json, pos, key)) {
            break;
        }
        skip_ws(json, pos);
        if (pos >= json.size() || json[pos] != ':') {
            break;
        }
        ++pos;
        std::string val;
        if (!parse_json_string_at(json, pos, val)) {
            break;
        }
        out_map[key] = val;
        skip_ws(json, pos);
        if (pos < json.size() && json[pos] == ',') {
            ++pos;
        }
    }
}

void write_string_set(std::FILE* f,
                      const char* name,
                      const std::unordered_set<std::string>& set_vals,
                      bool trailing_comma) {
    std::fprintf(f, "  \"%s\": [", name);
    bool first = true;
    for (const auto& item : set_vals) {
        if (!first) {
            std::fprintf(f, ", ");
        }
        std::fprintf(f, "\"%s\"", json_escape(item).c_str());
        first = false;
    }
    std::fprintf(f, "]%s\n", trailing_comma ? "," : "");
}

void write_int_map(std::FILE* f,
                   const char* name,
                   const std::unordered_map<std::string, int>& map_vals,
                   bool trailing_comma) {
    std::fprintf(f, "  \"%s\": {", name);
    bool first = true;
    for (const auto& kv : map_vals) {
        if (!first) {
            std::fprintf(f, ", ");
        }
        std::fprintf(f, "\"%s\": %d", json_escape(kv.first).c_str(), kv.second);
        first = false;
    }
    std::fprintf(f, "}%s\n", trailing_comma ? "," : "");
}

void write_bool_map(std::FILE* f,
                    const char* name,
                    const std::unordered_map<std::string, bool>& map_vals,
                    bool trailing_comma) {
    std::fprintf(f, "  \"%s\": {", name);
    bool first = true;
    for (const auto& kv : map_vals) {
        if (!first) {
            std::fprintf(f, ", ");
        }
        std::fprintf(f, "\"%s\": %s",
                     json_escape(kv.first).c_str(),
                     kv.second ? "true" : "false");
        first = false;
    }
    std::fprintf(f, "}%s\n", trailing_comma ? "," : "");
}

void write_string_map(std::FILE* f,
                      const char* name,
                      const std::unordered_map<std::string, std::string>& map_vals,
                      bool trailing_comma) {
    std::fprintf(f, "  \"%s\": {", name);
    bool first = true;
    for (const auto& kv : map_vals) {
        if (!first) {
            std::fprintf(f, ", ");
        }
        std::fprintf(f, "\"%s\": \"%s\"",
                     json_escape(kv.first).c_str(),
                     json_escape(kv.second).c_str());
        first = false;
    }
    std::fprintf(f, "}%s\n", trailing_comma ? "," : "");
}

}  // namespace

bool SaveSystem::ensure_save_dir() {
    struct stat st{};
    if (stat(kSaveDir, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    if (mkdir(kSaveDir, 0777) == 0 || errno == EEXIST) {
        return true;
    }
    std::printf("[SAEKO][Save] ERROR: mkdir %s fallo (errno=%d)\n", kSaveDir, errno);
    return false;
}

bool SaveSystem::load_settings(GameSettings& out_cfg) {
    std::string json;
    if (!read_file_to_string(kSettingsPath, json)) {
        return false;
    }

    std::string parsed_lang;
    if (!read_string_field(json, "Lang", parsed_lang) || !is_valid_language(parsed_lang)) {
        return false;
    }
    out_cfg.lang = parsed_lang;

    bool fs = out_cfg.fullscreen;
    if (read_bool_field(json, "Fullscreen", fs)) {
        out_cfg.fullscreen = fs;
    }

    int fx = out_cfg.fx_volume;
    if (read_int_field(json, "FXVolume", fx)) {
        out_cfg.fx_volume = clamp_vol_10(fx);
    }

    int bgm = out_cfg.music_volume;
    if (read_int_field(json, "MusicVolume", bgm)) {
        out_cfg.music_volume = clamp_vol_10(bgm);
    }

    bool confirm_circle = out_cfg.confirm_circle;
    if (read_bool_field(json, "ConfirmCircle", confirm_circle)) {
        out_cfg.confirm_circle = confirm_circle;
    }

    std::string speed;
    if (read_string_field(json, "AnswerSpeed", speed) &&
        (speed == "speed_normal" || speed == "speed_slow")) {
        out_cfg.answer_speed = speed;
    }

    std::string bg;
    if (read_string_field(json, "DialogueBackground", bg) &&
        (bg == "effect_normal" || bg == "effect_readability")) {
        out_cfg.dialogue_background = bg;
    }

    return true;
}

bool SaveSystem::save_settings(const GameSettings& cfg) {
    if (!ensure_save_dir()) {
        return false;
    }

    const std::string tmp_path = std::string(kSettingsPath) + ".tmp"; std::FILE* f = std::fopen(tmp_path.c_str(), "wb");
    if (!f) {
        std::printf("[SAEKO][Save] No se pudo escribir %s (errno=%d)\n",
                    kSettingsPath, errno);
        return false;
    }

    std::fprintf(f,
                 "{\n"
                 "  \"Fullscreen\": %s,\n"
                 "  \"Lang\": \"%s\",\n"
                 "  \"FXVolume\": %d,\n"
                 "  \"MusicVolume\": %d,\n"
                 "  \"ConfirmCircle\": %s,\n"
                 "  \"Resolution\": \"%s\",\n"
                 "  \"WindowedResolution\": \"%s\",\n"
                 "  \"AnswerSpeed\": \"%s\",\n"
                 "  \"DialogueBackground\": \"%s\"\n"
                 "}\n",
                 cfg.fullscreen ? "true" : "false",
                 json_escape(cfg.lang).c_str(),
                 clamp_vol_10(cfg.fx_volume),
                 clamp_vol_10(cfg.music_volume),
                 cfg.confirm_circle ? "true" : "false",
                 json_escape(cfg.resolution).c_str(),
                 json_escape(cfg.windowed_resolution).c_str(),
                 json_escape(cfg.answer_speed).c_str(),
                 json_escape(cfg.dialogue_background).c_str());

    std::fflush(f);
    if (std::fclose(f) != 0 || std::rename(tmp_path.c_str(), kSettingsPath) != 0) { return false; }
    std::printf("[SAEKO][Save] Settings guardados (lang=%s, bgm=%d, fx=%d, confirm=%s)\n",
                cfg.lang.c_str(),
                cfg.music_volume,
                cfg.fx_volume,
                cfg.confirm_circle ? "O" : "X");
    return true;
}

std::string SaveSystem::slot_path(int slot) {
    if (slot < 0) slot = 0;
    if (slot >= kSlotCount) slot = kSlotCount - 1;
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s/save_slot%d.json", kSaveDir, slot);
    return std::string(buf);
}

bool SaveSystem::has_save_data(int slot) {
    if (slot >= 0) {
        const std::string path = slot_path(slot);
        struct stat st{};
        return stat(path.c_str(), &st) == 0 && st.st_size > 0;
    }
    for (int i = 0; i < kSlotCount; ++i) {
        if (has_save_data(i)) return true;
    }
    return false;
}

bool SaveSystem::save_game(const SaveData& data, int slot) {
    if (!ensure_save_dir()) {
        return false;
    }
    const std::string target = slot_path(slot);
    const std::string tmp_path = target + ".tmp";
    std::FILE* f = std::fopen(tmp_path.c_str(), "wb");
    if (!f) {
        std::printf("[SAEKO][Save] No se pudo escribir %s (errno=%d)\n", target.c_str(), errno);
        return false;
    }

    const GameState& gs = data.state;
    std::fprintf(f, "{\n");
    std::fprintf(f, "  \"ScriptPath\": \"%s\",\n", json_escape(data.script_path).c_str());
    std::fprintf(f, "  \"Skit\": \"%s\",\n", json_escape(data.skit).c_str());
    std::fprintf(f, "  \"SavedAt\": \"%s\",\n", json_escape(data.saved_at).c_str());
    std::fprintf(f, "  \"Language\": \"%s\",\n", json_escape(gs.language).c_str());
    std::fprintf(f, "  \"Chapter\": %d,\n", gs.chapter);
    std::fprintf(f, "  \"SaekoSize\": %d,\n", gs.saeko_size);
    std::fprintf(f, "  \"Undead\": %s,\n", gs.undead ? "true" : "false");

    write_int_map(f, "Flags", gs.flags, true);
    write_string_set(f, "TalkedTo", gs.talked_to, true);
    write_string_set(f, "KnownCharacters", gs.known_characters, true);
    write_bool_map(f, "Survivors", gs.survivors, true);
    write_int_map(f, "Health", gs.health, true);
    write_string_set(f, "Inventory", gs.inventory, true);
    write_string_set(f, "Objects", gs.objects, true);
    write_string_map(f, "Variants", gs.variants, true);
    write_string_set(f, "Achievements", gs.achievements, true);
    write_string_set(f, "FirstTimeSeen", gs.first_time_seen, false);

    std::fprintf(f, "}\n");
    std::fflush(f);
    if (std::fclose(f) != 0 || std::rename(tmp_path.c_str(), target.c_str()) != 0) {
        return false;
    }

    std::printf("[SAEKO][Save] Guardado en slot %s (cap=%d, script=%s)\n",
                (slot == 0) ? "auto" : std::to_string(slot).c_str(),
                gs.chapter, data.script_path.c_str());
    return true;
}

bool SaveSystem::load_game(SaveData& out_data, int slot) {
    const std::string target = slot_path(slot);
    std::string json;
    if (!read_file_to_string(target.c_str(), json)) {
        return false;
    }

    out_data.state.reset_defaults();
    read_string_field(json, "ScriptPath", out_data.script_path);
    read_string_field(json, "Skit", out_data.skit);
    read_string_field(json, "SavedAt", out_data.saved_at);

    std::string lang;
    if (read_string_field(json, "Language", lang) && is_valid_language(lang)) {
        out_data.state.language = lang;
    }
    read_int_field(json, "Chapter", out_data.state.chapter);
    read_int_field(json, "SaekoSize", out_data.state.saeko_size);
    read_bool_field(json, "Undead", out_data.state.undead);

    read_int_map_field(json, "Flags", out_data.state.flags);
    read_string_set_field(json, "TalkedTo", out_data.state.talked_to);
    read_string_set_field(json, "KnownCharacters", out_data.state.known_characters);
    read_bool_map_field(json, "Survivors", out_data.state.survivors);
    read_int_map_field(json, "Health", out_data.state.health);
    read_string_set_field(json, "Inventory", out_data.state.inventory);
    read_string_set_field(json, "Objects", out_data.state.objects);
    read_string_map_field(json, "Variants", out_data.state.variants);
    read_string_set_field(json, "Achievements", out_data.state.achievements);
    read_string_set_field(json, "FirstTimeSeen", out_data.state.first_time_seen);

    return !out_data.script_path.empty();
}

SaveSlotInfo SaveSystem::get_slot_info(int slot) {
    SaveSlotInfo info;
    info.slot = slot;
    SaveData data;
    if (load_game(data, slot)) {
        info.occupied = true;
        info.chapter = data.state.chapter;
        info.script_path = data.script_path;
        info.skit = data.skit;
        info.saved_at = data.saved_at;
    }
    return info;
}

}  // namespace saeko
