#include "csv_parser.hpp"

#include <cstdio>
#include <cstdlib>

namespace saeko {

namespace {

std::string trim_ascii(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) {
        --end;
    }
    return s.substr(start, end - start);
}

std::uint16_t count_leading_spaces(const std::string& s) {
    std::uint16_t count = 0;
    while (count < s.size() && s[count] == ' ') {
        ++count;
    }
    return count;
}

bool row_is_empty(const std::vector<std::string>& row) {
    if (row.empty()) {
        return true;
    }
    for (const std::string& cell : row) {
        if (!cell.empty()) {
            return false;
        }
    }
    return true;
}

int parse_int_or(const std::string& s, int fallback) {
    if (s.empty()) {
        return fallback;
    }
    char* endptr = nullptr;
    const long val = std::strtol(s.c_str(), &endptr, 10);
    if (endptr == s.c_str()) {
        return fallback;
    }
    return static_cast<int>(val);
}

std::uint8_t parse_u8_or(const std::string& s, std::uint8_t fallback) {
    const int val = parse_int_or(s, static_cast<int>(fallback));
    if (val < 0) {
        return 0;
    }
    if (val > 255) {
        return 255;
    }
    return static_cast<std::uint8_t>(val);
}

double parse_double_or(const std::string& s, double fallback) {
    if (s.empty()) {
        return fallback;
    }
    char* endptr = nullptr;
    const double val = std::strtod(s.c_str(), &endptr);
    if (endptr == s.c_str()) {
        return fallback;
    }
    return val;
}

}  // namespace

bool read_file_bytes(const char* path, std::string& out_bytes) {
    out_bytes.clear();
    if (!path || path[0] == '\0') {
        return false;
    }

    std::FILE* file = std::fopen(path, "rb");
    if (!file) {
        std::printf("[SAEKO][CSV] No se pudo abrir: %s\n", path);
        return false;
    }

    char buffer[4096];
    while (true) {
        const std::size_t read_n = std::fread(buffer, 1, sizeof(buffer), file);
        if (read_n > 0) {
            out_bytes.append(buffer, read_n);
        }
        if (read_n < sizeof(buffer)) {
            if (std::ferror(file)) {
                std::printf("[SAEKO][CSV] Error leyendo: %s\n", path);
                std::fclose(file);
                out_bytes.clear();
                return false;
            }
            break;
        }
    }
    std::fclose(file);

    // Quitar BOM UTF-8 si existiera.
    if (out_bytes.size() >= 3 &&
        static_cast<unsigned char>(out_bytes[0]) == 0xEF &&
        static_cast<unsigned char>(out_bytes[1]) == 0xBB &&
        static_cast<unsigned char>(out_bytes[2]) == 0xBF) {
        out_bytes.erase(0, 3);
    }
    return true;
}

std::vector<std::vector<std::string>> parse_csv_buffer(const char* data,
                                                       std::size_t size,
                                                       bool skip_empty_rows) {
    std::vector<std::vector<std::string>> rows;
    if (!data || size == 0) {
        return rows;
    }

    std::vector<std::string> current_row;
    std::string current_cell;
    bool in_quotes = false;
    bool cell_has_content = false;

    std::size_t i = 0;
    while (i < size) {
        const char c = data[i];

        if (in_quotes) {
            if (c == '"') {
                if (i + 1 < size && data[i + 1] == '"') {
                    current_cell.push_back('"');
                    i += 2;
                    continue;
                }
                in_quotes = false;
                ++i;
                continue;
            }
            if (c == '\r') {
                // Normaliza CRLF dentro de celda a LF.
                if (i + 1 < size && data[i + 1] == '\n') {
                    current_cell.push_back('\n');
                    i += 2;
                    continue;
                }
                current_cell.push_back('\n');
                ++i;
                continue;
            }
            current_cell.push_back(c);
            ++i;
            continue;
        }

        if (c == '"' && current_cell.empty() && !cell_has_content) {
            in_quotes = true;
            cell_has_content = true;
            ++i;
            continue;
        }

        if (c == ',') {
            current_row.push_back(std::move(current_cell));
            current_cell.clear();
            cell_has_content = false;
            ++i;
            continue;
        }

        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < size && data[i + 1] == '\n') {
                ++i;
            }
            current_row.push_back(std::move(current_cell));
            current_cell.clear();
            cell_has_content = false;
            if (!skip_empty_rows || !row_is_empty(current_row)) {
                rows.push_back(std::move(current_row));
            }
            current_row.clear();
            ++i;
            continue;
        }

        current_cell.push_back(c);
        cell_has_content = true;
        ++i;
    }

    if (in_quotes || cell_has_content || !current_row.empty()) {
        current_row.push_back(std::move(current_cell));
        if (!skip_empty_rows || !row_is_empty(current_row)) {
            rows.push_back(std::move(current_row));
        }
    }

    return rows;
}

bool load_csv_file(const char* path,
                   std::vector<std::vector<std::string>>& out_rows,
                   bool skip_empty_rows) {
    out_rows.clear();
    std::string bytes;
    if (!read_file_bytes(path, bytes)) {
        return false;
    }
    out_rows = parse_csv_buffer(bytes.data(), bytes.size(), skip_empty_rows);
    return true;
}

bool load_script_csv(const char* path, std::vector<ScriptCommand>& out_commands) {
    out_commands.clear();
    std::vector<std::vector<std::string>> rows;
    if (!load_csv_file(path, rows, true)) {
        return false;
    }

    out_commands.reserve(rows.size());
    for (std::size_t idx = 0; idx < rows.size(); ++idx) {
        std::vector<std::string>& row = rows[idx];
        if (row.empty()) {
            continue;
        }

        const std::uint16_t indent = count_leading_spaces(row[0]);
        std::string token = trim_ascii(row[0]);
        if (token.empty() || token[0] == '#') {
            continue;
        }
        // Resto de depuracion documentado en tools/FORMATS.md (en/day_1.csv:118).
        if (token == "test_ignore") {
            continue;
        }

        ScriptCommand cmd;
        cmd.token = std::move(token);
        cmd.line_number = static_cast<std::uint32_t>(idx + 1);
        cmd.indent = indent;
        if (row.size() > 1) {
            cmd.args.reserve(row.size() - 1);
            for (std::size_t col = 1; col < row.size(); ++col) {
                cmd.args.push_back(std::move(row[col]));
            }
        }
        out_commands.push_back(std::move(cmd));
    }
    return true;
}

std::vector<std::string> split_pipe_values(const std::string& value) {
    std::vector<std::string> parts;
    if (value.empty()) {
        return parts;
    }
    std::size_t start = 0;
    while (start <= value.size()) {
        const std::size_t pos = value.find('|', start);
        if (pos == std::string::npos) {
            parts.push_back(value.substr(start));
            break;
        }
        parts.push_back(value.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

bool load_csv_table(const char* path, CsvTable& out_table, bool has_header) {
    out_table.headers.clear();
    out_table.rows.clear();

    std::vector<std::vector<std::string>> raw_rows;
    if (!load_csv_file(path, raw_rows, true)) {
        return false;
    }

    std::size_t start_row = 0;
    if (has_header && !raw_rows.empty()) {
        out_table.headers = std::move(raw_rows[0]);
        start_row = 1;
    }
    for (std::size_t i = start_row; i < raw_rows.size(); ++i) {
        if (raw_rows[i].empty()) {
            continue;
        }
        const std::string first = trim_ascii(raw_rows[i][0]);
        if (!first.empty() && first[0] == '#') {
            continue;
        }
        out_table.rows.push_back(std::move(raw_rows[i]));
    }
    return true;
}

bool load_speakers_csv(const char* path, std::vector<SpeakerEntry>& out_speakers) {
    out_speakers.clear();
    CsvTable table;
    if (!load_csv_table(path, table, true)) {
        return false;
    }

    out_speakers.reserve(table.rows.size());
    for (const std::vector<std::string>& row : table.rows) {
        if (row.size() < 5) {
            continue;
        }
        SpeakerEntry entry;
        entry.id = trim_ascii(row[0]);
        entry.name = row[1];
        entry.r = parse_u8_or(row[2], 255);
        entry.g = parse_u8_or(row[3], 255);
        entry.b = parse_u8_or(row[4], 255);
        if (!entry.id.empty()) {
            out_speakers.push_back(std::move(entry));
        }
    }
    return true;
}

bool load_faces_csv(const char* path, std::vector<FaceEntry>& out_faces) {
    out_faces.clear();
    CsvTable table;
    if (!load_csv_table(path, table, true)) {
        return false;
    }

    out_faces.reserve(table.rows.size());
    for (const std::vector<std::string>& row : table.rows) {
        if (row.size() < 9) {
            continue;
        }
        FaceEntry entry;
        entry.id = trim_ascii(row[0]);
        entry.name = row[1];
        entry.r = parse_u8_or(row[2], 255);
        entry.g = parse_u8_or(row[3], 255);
        entry.b = parse_u8_or(row[4], 255);
        entry.left = parse_int_or(row[5], -1);
        entry.top = parse_int_or(row[6], -1);
        entry.right = parse_int_or(row[7], -1);
        entry.bottom = parse_int_or(row[8], -1);
        if (!entry.id.empty()) {
            out_faces.push_back(std::move(entry));
        }
    }
    return true;
}

bool load_musics_csv(const char* path, std::vector<MusicEntry>& out_musics) {
    out_musics.clear();
    CsvTable table;
    if (!load_csv_table(path, table, true)) {
        return false;
    }

    out_musics.reserve(table.rows.size());
    for (const std::vector<std::string>& row : table.rows) {
        if (row.size() < 5) {
            continue;
        }
        MusicEntry entry;
        entry.scene = trim_ascii(row[0]);
        entry.id = trim_ascii(row[1]);
        entry.name = row[2];
        entry.loop_begins_at = parse_double_or(row[3], 0.0);
        entry.loop_ends_at = parse_double_or(row[4], 0.0);
        if (!entry.scene.empty() && !entry.id.empty()) {
            out_musics.push_back(std::move(entry));
        }
    }
    return true;
}

bool load_ui_csv(const char* path, std::vector<UiEntry>& out_ui) {
    out_ui.clear();
    CsvTable table;
    if (!load_csv_table(path, table, false)) {
        return false;
    }

    out_ui.reserve(table.rows.size());
    for (const std::vector<std::string>& row : table.rows) {
        if (row.size() < 3) {
            continue;
        }
        UiEntry entry;
        entry.group = trim_ascii(row[0]);
        entry.key = trim_ascii(row[1]);
        entry.text = row[2];
        if (!entry.group.empty() && !entry.key.empty()) {
            out_ui.push_back(std::move(entry));
        }
    }
    return true;
}

std::string format_ui_template(
    const std::string& tmpl,
    const std::vector<std::pair<std::string, std::string>>& vars) {
    std::string out;
    out.reserve(tmpl.size());

    std::size_t i = 0;
    while (i < tmpl.size()) {
        if (tmpl[i] == '$' && i + 1 < tmpl.size() && tmpl[i + 1] == '{') {
            const std::size_t close = tmpl.find('}', i + 2);
            if (close != std::string::npos) {
                const std::string key = tmpl.substr(i + 2, close - (i + 2));
                bool replaced = false;
                for (const auto& kv : vars) {
                    if (kv.first == key) {
                        out.append(kv.second);
                        replaced = true;
                        break;
                    }
                }
                if (!replaced) {
                    out.append(tmpl, i, close - i + 1);
                }
                i = close + 1;
                continue;
            }
        }
        out.push_back(tmpl[i]);
        ++i;
    }
    return out;
}

}  // namespace saeko



