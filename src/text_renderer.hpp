#pragma once

// text_renderer.hpp - Renderizador de texto bitmap + CJK TrueType UTF-8 sin SDL_ttf.
//
// Reglas (AGENTS.md 2.2.1):
//   - Sin SDL2_ttf, freetype ni harfbuzz (ausentes en el toolchain).
//   - Compatible con escalado nearest-neighbor en lienzo logico 1280x720.

#include <SDL2/SDL.h>

#include <cstdint>
#include <string>

namespace saeko {

class TextRenderer {
public:
    static constexpr int kGlyphWidth = 8;
    static constexpr int kGlyphHeight = 8;

    // Dibuja texto UTF-8 con saltos '\n' y ajuste de linea opcional (max_width > 0).
    static void draw_text(SDL_Renderer* renderer,
                          const std::string& text,
                          int x,
                          int y,
                          int scale,
                          SDL_Color color,
                          int max_width = 0,
                          bool centered = false);

    // Dibuja texto con sombra desplazada (1*scale px) para legibilidad sobre fondos.
    static void draw_text_shadow(SDL_Renderer* renderer,
                                 const std::string& text,
                                 int x,
                                 int y,
                                 int scale,
                                 SDL_Color color,
                                 int max_width = 0,
                                 bool centered = false);

    // Calcula ancho en pixeles de una linea simple (sin '\n').
    static int measure_line_width(const std::string& line, int scale);

    // Decodifica el siguiente codepoint UTF-8 y avanza el indice.
    static std::uint32_t next_utf8(const std::string& text, std::size_t& index);

    // Libera las texturas de glifos CJK cacheadas.
    static void shutdown();
};

}  // namespace saeko
