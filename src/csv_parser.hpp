#pragma once

// csv_parser.hpp - Parser RFC 4180 para guiones y tablas CSV de SAEKO (PS4).
//
// Especificacion cerrada en tools/FORMATS.md (secciones 4.1 y 5.1-5.6).
// Restricciones (AGENTS.md):
//   - Compatible con OpenOrbis (-nostdlib -nostdinc, newlib/FreeBSD 12).
//   - Sin excepciones C++, sin RTTI, sin dependencias externas.

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace saeko {

// Fila de un guion CSV ya normalizada.
struct ScriptCommand {
    std::string token;               // Columna 0 sin espacios iniciales/finales
    std::vector<std::string> args;   // Columnas 1..N (preserva argumentos vacios "")
    std::uint32_t line_number = 0;   // Indice de fila logico (1-based)
    std::uint16_t indent = 0;        // Espacios iniciales en col 0 (solo diagnostico)
};

// Tabla CSV generica (cabecera opcional + filas).
struct CsvTable {
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;
};

// Fila de speakers.csv (id,name,red,green,blue).
struct SpeakerEntry {
    std::string id;
    std::string name;
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
};

// Fila de faces.csv (ID,Name,R,G,B,Left,Top,Right,Bottom).
struct FaceEntry {
    std::string id;
    std::string name;
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    int left = -1;
    int top = -1;
    int right = -1;
    int bottom = -1;
};

// Fila de data/musics.csv (scene,id,name,loop_begins_at,loop_ends_at).
struct MusicEntry {
    std::string scene;
    std::string id;
    std::string name;
    double loop_begins_at = 0.0;
    double loop_ends_at = 0.0;
};

// Fila de ui.csv (grupo,clave,texto; sin cabecera).
struct UiEntry {
    std::string group;
    std::string key;
    std::string text;
};

// Lee un fichero completo en memoria (p. ej. desde /app0/assets/...).
// Elimina el BOM UTF-8 si estuviera presente. Devuelve false si falla la lectura.
bool read_file_bytes(const char* path, std::string& out_bytes);

// Parsea un buffer CSV RFC 4180 (soporta comillas "", saltos \n/\r\n internos).
std::vector<std::vector<std::string>> parse_csv_buffer(const char* data,
                                                       std::size_t size,
                                                       bool skip_empty_rows = true);

// Carga y parsea un fichero CSV desde disco (/app0/assets/...).
bool load_csv_file(const char* path,
                   std::vector<std::vector<std::string>>& out_rows,
                   bool skip_empty_rows = true);

// Carga un guion CSV (day_*, night_*, basic/*, nightmisc.csv):
//   - hace trim al token en columna 0 sin depender de la indentacion,
//   - omite filas en blanco, comentarios '#' y el resto de depuracion 'test_ignore',
//   - conserva argumentos vacios "" y saltos internos en celdas de dialogo.
bool load_script_csv(const char* path, std::vector<ScriptCommand>& out_commands);

// Divide argumentos separados por '|' (usado en 'q', 'allow' y 'action').
std::vector<std::string> split_pipe_values(const std::string& value);

// Carga una tabla CSV generica (con o sin fila de cabecera).
bool load_csv_table(const char* path, CsvTable& out_table, bool has_header = true);

// Cargadores tipados para las tablas principales del motor.
bool load_speakers_csv(const char* path, std::vector<SpeakerEntry>& out_speakers);
bool load_faces_csv(const char* path, std::vector<FaceEntry>& out_faces);
bool load_musics_csv(const char* path, std::vector<MusicEntry>& out_musics);
bool load_ui_csv(const char* path, std::vector<UiEntry>& out_ui);

// Sustituye placeholders ${clave} en textos de ui.csv.
std::string format_ui_template(
    const std::string& tmpl,
    const std::vector<std::pair<std::string, std::string>>& vars);

}  // namespace saeko


