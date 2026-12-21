#include "text_renderer.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>

namespace saeko {

namespace {

const std::uint8_t kFont8x8[95][8] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},  // ' '
    {0x18, 0x3C, 0x3C, 0x18, 0x18, 0x00, 0x18, 0x00},  // '!'
    {0x36, 0x36, 0x12, 0x00, 0x00, 0x00, 0x00, 0x00},  // '"'
    {0x36, 0x36, 0x7F, 0x36, 0x7F, 0x36, 0x36, 0x00},  // '#'
    {0x0C, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x0C, 0x00},  // '$'
    {0x00, 0x63, 0x33, 0x18, 0x0C, 0x66, 0x63, 0x00},  // '%'
    {0x1C, 0x36, 0x1C, 0x6E, 0x3B, 0x33, 0x6E, 0x00},  // '&'
    {0x06, 0x06, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00},  // '''
    {0x18, 0x0C, 0x06, 0x06, 0x06, 0x0C, 0x18, 0x00},  // '('
    {0x06, 0x0C, 0x18, 0x18, 0x18, 0x0C, 0x06, 0x00},  // ')'
    {0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00},  // '*'
    {0x00, 0x0C, 0x0C, 0x3F, 0x0C, 0x0C, 0x00, 0x00},  // '+'
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x06},  // ','
    {0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00},  // '-'
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x00},  // '.'
    {0x60, 0x30, 0x18, 0x0C, 0x06, 0x03, 0x01, 0x00},  // '/'
    {0x3E, 0x63, 0x73, 0x7B, 0x6F, 0x67, 0x3E, 0x00},  // '0'
    {0x0C, 0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x3F, 0x00},  // '1'
    {0x1E, 0x33, 0x30, 0x1C, 0x06, 0x33, 0x3F, 0x00},  // '2'
    {0x1E, 0x33, 0x30, 0x1C, 0x30, 0x33, 0x1E, 0x00},  // '3'
    {0x38, 0x3C, 0x36, 0x33, 0x7F, 0x30, 0x78, 0x00},  // '4'
    {0x3F, 0x03, 0x1F, 0x30, 0x30, 0x33, 0x1E, 0x00},  // '5'
    {0x1C, 0x06, 0x03, 0x1F, 0x33, 0x33, 0x1E, 0x00},  // '6'
    {0x3F, 0x33, 0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x00},  // '7'
    {0x1E, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x1E, 0x00},  // '8'
    {0x1E, 0x33, 0x33, 0x3E, 0x30, 0x18, 0x0E, 0x00},  // '9'
    {0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x00},  // ':'
    {0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x06},  // ';'
    {0x18, 0x0C, 0x06, 0x03, 0x06, 0x0C, 0x18, 0x00},  // '<'
    {0x00, 0x00, 0x3F, 0x00, 0x00, 0x3F, 0x00, 0x00},  // '='
    {0x06, 0x0C, 0x18, 0x30, 0x18, 0x0C, 0x06, 0x00},  // '>'
    {0x1E, 0x33, 0x30, 0x18, 0x0C, 0x00, 0x0C, 0x00},  // '?'
    {0x3E, 0x63, 0x7B, 0x7B, 0x7B, 0x03, 0x1E, 0x00},  // '@'
    {0x0C, 0x1E, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x00},  // 'A'
    {0x3F, 0x66, 0x66, 0x3E, 0x66, 0x66, 0x3F, 0x00},  // 'B'
    {0x3C, 0x66, 0x03, 0x03, 0x03, 0x66, 0x3C, 0x00},  // 'C'
    {0x1F, 0x36, 0x66, 0x66, 0x66, 0x36, 0x1F, 0x00},  // 'D'
    {0x7F, 0x46, 0x16, 0x1E, 0x16, 0x46, 0x7F, 0x00},  // 'E'
    {0x7F, 0x46, 0x16, 0x1E, 0x16, 0x06, 0x0F, 0x00},  // 'F'
    {0x3C, 0x66, 0x03, 0x03, 0x73, 0x66, 0x7C, 0x00},  // 'G'
    {0x33, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x33, 0x00},  // 'H'
    {0x1E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},  // 'I'
    {0x78, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E, 0x00},  // 'J'
    {0x67, 0x66, 0x36, 0x1E, 0x36, 0x66, 0x67, 0x00},  // 'K'
    {0x0F, 0x06, 0x06, 0x06, 0x46, 0x66, 0x7F, 0x00},  // 'L'
    {0x63, 0x77, 0x7F, 0x7F, 0x6B, 0x63, 0x63, 0x00},  // 'M'
    {0x63, 0x67, 0x6F, 0x7B, 0x73, 0x63, 0x63, 0x00},  // 'N'
    {0x1C, 0x36, 0x63, 0x63, 0x63, 0x36, 0x1C, 0x00},  // 'O'
    {0x3F, 0x66, 0x66, 0x3E, 0x06, 0x06, 0x0F, 0x00},  // 'P'
    {0x1E, 0x33, 0x33, 0x33, 0x3B, 0x1E, 0x38, 0x00},  // 'Q'
    {0x3F, 0x66, 0x66, 0x3E, 0x36, 0x66, 0x67, 0x00},  // 'R'
    {0x1E, 0x33, 0x07, 0x0E, 0x38, 0x33, 0x1E, 0x00},  // 'S'
    {0x3F, 0x2D, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},  // 'T'
    {0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x3F, 0x00},  // 'U'
    {0x33, 0x33, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00},  // 'V'
    {0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63, 0x00},  // 'W'
    {0x63, 0x63, 0x36, 0x1C, 0x1C, 0x36, 0x63, 0x00},  // 'X'
    {0x33, 0x33, 0x33, 0x1E, 0x0C, 0x0C, 0x1E, 0x00},  // 'Y'
    {0x7F, 0x63, 0x31, 0x18, 0x4C, 0x66, 0x7F, 0x00},  // 'Z'
    {0x1E, 0x06, 0x06, 0x06, 0x06, 0x06, 0x1E, 0x00},  // '['
    {0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x40, 0x00},  // '\'
    {0x1E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x1E, 0x00},  // ']'
    {0x08, 0x1C, 0x36, 0x63, 0x00, 0x00, 0x00, 0x00},  // '^'
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF},  // '_'
    {0x0C, 0x0C, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00},  // '`'
    {0x00, 0x00, 0x1E, 0x30, 0x3E, 0x33, 0x6E, 0x00},  // 'a'
    {0x07, 0x06, 0x06, 0x3E, 0x66, 0x66, 0x3B, 0x00},  // 'b'
    {0x00, 0x00, 0x1E, 0x33, 0x03, 0x33, 0x1E, 0x00},  // 'c'
    {0x38, 0x30, 0x30, 0x3E, 0x33, 0x33, 0x6E, 0x00},  // 'd'
    {0x00, 0x00, 0x1E, 0x33, 0x3F, 0x03, 0x1E, 0x00},  // 'e'
    {0x1C, 0x36, 0x06, 0x0F, 0x06, 0x06, 0x0F, 0x00},  // 'f'
    {0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x1F},  // 'g'
    {0x07, 0x06, 0x36, 0x6E, 0x66, 0x66, 0x67, 0x00},  // 'h'
    {0x0C, 0x00, 0x0E, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},  // 'i'
    {0x30, 0x00, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E},  // 'j'
    {0x07, 0x06, 0x66, 0x36, 0x1E, 0x36, 0x67, 0x00},  // 'k'
    {0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},  // 'l'
    {0x00, 0x00, 0x33, 0x7F, 0x7F, 0x6B, 0x63, 0x00},  // 'm'
    {0x00, 0x00, 0x1F, 0x33, 0x33, 0x33, 0x33, 0x00},  // 'n'
    {0x00, 0x00, 0x1E, 0x33, 0x33, 0x33, 0x1E, 0x00},  // 'o'
    {0x00, 0x00, 0x3B, 0x66, 0x66, 0x3E, 0x06, 0x0F},  // 'p'
    {0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x78},  // 'q'
    {0x00, 0x00, 0x3B, 0x6E, 0x66, 0x06, 0x0F, 0x00},  // 'r'
    {0x00, 0x00, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x00},  // 's'
    {0x08, 0x0C, 0x3E, 0x0C, 0x0C, 0x2C, 0x18, 0x00},  // 't'
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x6E, 0x00},  // 'u'
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00},  // 'v'
    {0x00, 0x00, 0x63, 0x6B, 0x7F, 0x7F, 0x36, 0x00},  // 'w'
    {0x00, 0x00, 0x63, 0x36, 0x1C, 0x36, 0x63, 0x00},  // 'x'
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x3E, 0x30, 0x1F},  // 'y'
    {0x00, 0x00, 0x3F, 0x19, 0x0C, 0x26, 0x3F, 0x00},  // 'z'
    {0x38, 0x0C, 0x0C, 0x07, 0x0C, 0x0C, 0x38, 0x00},  // '{'
    {0x18, 0x18, 0x18, 0x00, 0x18, 0x18, 0x18, 0x00},  // '|'
    {0x07, 0x0C, 0x0C, 0x38, 0x0C, 0x0C, 0x07, 0x00},  // '}'
    {0x6E, 0x3B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},  // '~'
};

const std::uint8_t kFallbackGlyph[8] = {
    0x7E, 0x42, 0x5A, 0x5A, 0x5A, 0x42, 0x7E, 0x00
};

// Altura base de rasterizacion entera (12 px -> encaja limpio con altura 8*scale a 0.75x)
constexpr float kBasePixelHeight = 12.0f;

struct FontFace {
    stbtt_fontinfo info{};
    float scale = 0.0f;
    int ascent = 10;
};

struct CjkGlyph {
    bool valid = false;
    SDL_Texture* tex = nullptr;
    int w = 0;
    int h = 0;
    int xoff = 0;
    int yoff = 0;
    int ascent = 10;
    int advance_base = 12;  // avance en pixeles a escala 1
};

struct CjkFontState {
    bool tried_load = false;
    bool loaded = false;
    std::vector<std::vector<unsigned char>> font_buffers;
    std::vector<FontFace> faces;
    std::unordered_map<std::uint32_t, CjkGlyph> cache;
};

CjkFontState& cjk_state() {
    static CjkFontState s;
    return s;
}

void append_font_file(CjkFontState& s, const char* const* candidate_paths, int count) {
    std::FILE* f = nullptr;
    for (int i = 0; i < count; ++i) {
        f = std::fopen(candidate_paths[i], "rb");
        if (f) break;
    }
    if (!f) return;

    std::fseek(f, 0, SEEK_END);
    const long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (sz <= 0) {
        std::fclose(f);
        return;
    }

    s.font_buffers.emplace_back(static_cast<std::size_t>(sz));
    std::vector<unsigned char>& buf = s.font_buffers.back();
    std::fread(buf.data(), 1, buf.size(), f);
    std::fclose(f);

    const int num_fonts = std::max(1, stbtt_GetNumberOfFonts(buf.data()));
    int added = 0;
    for (int idx = 0; idx < num_fonts; ++idx) {
        const int off = stbtt_GetFontOffsetForIndex(buf.data(), idx);
        if (off < 0) break;
        FontFace face;
        if (stbtt_InitFont(&face.info, buf.data(), off)) {
            face.scale = stbtt_ScaleForPixelHeight(&face.info, kBasePixelHeight);
            int asc = 0, desc = 0, gap = 0;
            stbtt_GetFontVMetrics(&face.info, &asc, &desc, &gap);
            face.ascent = static_cast<int>(asc * face.scale + 0.5f);
            s.faces.push_back(face);
            ++added;
        }
    }
    std::printf("[SAEKO][Text] Archivo de fuente cargado (%ld bytes, %d subfuentes)\n", sz, added);
}

bool ensure_cjk_font() {
    CjkFontState& s = cjk_state();
    if (s.tried_load) return s.loaded;
    s.tried_load = true;

    const char* cjk_paths[] = {
        "/app0/assets/full_cmp/fonts/cjk_font.ttc",
        "/app0/assets/full_cmp/fonts/cjk_font.ttf",
        "assets/full_cmp/fonts/cjk_font.ttc",
        "assets/full_cmp/fonts/cjk_font.ttf"
    };
    const char* kr_paths[] = {
        "/app0/assets/full_cmp/fonts/kr_font.ttf",
        "/app0/assets/full_cmp/fonts/kr_font.ttc",
        "assets/full_cmp/fonts/kr_font.ttf",
        "assets/full_cmp/fonts/kr_font.ttc"
    };

    append_font_file(s, cjk_paths, 4);
    append_font_file(s, kr_paths, 4);

    if (s.faces.empty()) return false;
    s.loaded = true;
    return true;
}

const FontFace* find_face_for_codepoint(std::uint32_t cp, int& out_glyph_idx) {
    CjkFontState& s = cjk_state();
    for (const FontFace& face : s.faces) {
        const int gi = stbtt_FindGlyphIndex(&face.info, static_cast<int>(cp));
        if (gi != 0) {
            out_glyph_idx = gi;
            return &face;
        }
    }
    out_glyph_idx = 0;
    return nullptr;
}

const CjkGlyph* get_cjk_glyph(SDL_Renderer* renderer, std::uint32_t cp) {
    if (!ensure_cjk_font()) return nullptr;
    CjkFontState& s = cjk_state();
    auto it = s.cache.find(cp);
    if (it != s.cache.end()) {
        return it->second.valid ? &it->second : nullptr;
    }

    CjkGlyph g;
    int glyph_idx = 0;
    const FontFace* face = find_face_for_codepoint(cp, glyph_idx);
    if (!face || glyph_idx == 0) {
        s.cache.emplace(cp, g);
        return nullptr;
    }

    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&face->info, glyph_idx, &adv, &lsb);
    g.advance_base = std::max(4, static_cast<int>(adv * face->scale + 0.5f));
    g.ascent = face->ascent;
    g.valid = true;

    int w = 0, h = 0, xoff = 0, yoff = 0;
    unsigned char* alpha = stbtt_GetGlyphBitmap(
        &face->info, 0, face->scale, glyph_idx, &w, &h, &xoff, &yoff);
    if (!renderer) {
        if (alpha) stbtt_FreeBitmap(alpha, nullptr);
        static CjkGlyph temp_metric;
        temp_metric = g;
        return &temp_metric;
    }

    if (alpha && w > 0 && h > 0) {
        std::vector<std::uint32_t> rgba(static_cast<std::size_t>(w * h));
        for (int i = 0; i < w * h; ++i) {
            const std::uint8_t a = alpha[i];
            rgba[static_cast<std::size_t>(i)] = (static_cast<std::uint32_t>(a) << 24) | 0x00FFFFFFu;
        }
        SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormatFrom(
            rgba.data(), w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888);
        if (surf) {
            g.tex = SDL_CreateTextureFromSurface(renderer, surf);
            if (g.tex) {
                SDL_SetTextureBlendMode(g.tex, SDL_BLENDMODE_BLEND);
            }
            SDL_FreeSurface(surf);
        }
        g.w = w;
        g.h = h;
        g.xoff = xoff;
        g.yoff = yoff;
    }
    if (alpha) stbtt_FreeBitmap(alpha, nullptr);

    auto res = s.cache.emplace(cp, g);
    return &res.first->second;
}

std::uint32_t normalize_codepoint(std::uint32_t cp) {
    switch (cp) {
        case 0x2018: case 0x2019: return '\'';
        case 0x201C: case 0x201D: return '"';
        case 0x2013: return '-';
        case 0x2192: return '>';
        case 0x00A0: return ' ';
        case 0x2014: return ensure_cjk_font() ? cp : '-';
        case 0x2026: return ensure_cjk_font() ? cp : '.';
        default: return cp;
    }
}

int glyph_advance_px(std::uint32_t cp, int scale, SDL_Renderer* renderer = nullptr) {
    cp = normalize_codepoint(cp);
    if (cp >= 0x20 && cp <= 0x7E) {
        return TextRenderer::kGlyphWidth * scale;
    }
    if (ensure_cjk_font()) {
        if (const CjkGlyph* g = get_cjk_glyph(renderer, cp)) {
            return g->advance_base * scale;
        }
        // Si no existe en la fuente, se dibujara kFallbackGlyph (8*scale)
        return TextRenderer::kGlyphWidth * scale;
    }
    return TextRenderer::kGlyphWidth * scale;
}

bool is_ascii_word_char(std::uint32_t cp) {
    return (cp >= 'A' && cp <= 'Z') ||
           (cp >= 'a' && cp <= 'z') ||
           (cp >= '0' && cp <= '9') ||
           cp == '\'' || cp == '-' || cp == '_';
}

bool is_cjk_no_line_start(std::uint32_t cp) {
    switch (cp) {
        case 0x3001:  // 、
        case 0x3002:  // 。
        case 0xFF0C:  // ，
        case 0xFF0E:  // ．
        case 0xFF01:  // ！
        case 0xFF1F:  // ？
        case 0xFF1A:  // ：
        case 0xFF1B:  // ；
        case 0x300D:  // 」
        case 0x300F:  // 』
        case 0xFF09:  // ）
        case 0x3011:  // 】
        case 0x300B:  // 》
        case 0x30FC:  // ー
            return true;
        default:
            return false;
    }
}

int draw_glyph(SDL_Renderer* renderer,
               std::uint32_t cp,
               int x,
               int y,
               int scale,
               SDL_Color color) {
    cp = normalize_codepoint(cp);
    if (cp >= 0x20 && cp <= 0x7E) {
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
        const std::uint8_t* rows = kFont8x8[cp - 0x20];
        for (int py = 0; py < 8; ++py) {
            const std::uint8_t bits = rows[py];
            if (bits == 0) continue;
            for (int px = 0; px < 8; ++px) {
                if ((bits & (1u << px)) != 0) {
                    SDL_Rect r{x + px * scale, y + py * scale, scale, scale};
                    SDL_RenderFillRect(renderer, &r);
                }
            }
        }
        return TextRenderer::kGlyphWidth * scale;
    }

    if (const CjkGlyph* g = get_cjk_glyph(renderer, cp)) {
        if (g->tex) {
            SDL_SetTextureColorMod(g->tex, color.r, color.g, color.b);
            SDL_SetTextureAlphaMod(g->tex, color.a);
            // Alinear linea base con la altura 8*scale de la fuente bitmap
            const int baseline = y + (TextRenderer::kGlyphHeight - 1) * scale;
            SDL_Rect dst{
                x + g->xoff * scale,
                baseline + g->yoff * scale,
                g->w * scale,
                g->h * scale
            };
            SDL_RenderCopy(renderer, g->tex, nullptr, &dst);
        }
        return g->advance_base * scale;
    }

    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (int py = 0; py < 8; ++py) {
        const std::uint8_t bits = kFallbackGlyph[py];
        for (int px = 0; px < 8; ++px) {
            if ((bits & (1u << px)) != 0) {
                SDL_Rect r{x + px * scale, y + py * scale, scale, scale};
                SDL_RenderFillRect(renderer, &r);
            }
        }
    }
    return TextRenderer::kGlyphWidth * scale;
}

std::vector<std::string> wrap_text(const std::string& text,
                                   int scale,
                                   int max_width,
                                   SDL_Renderer* renderer = nullptr) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t nl = text.find('\n', start);
        const std::string raw = (nl == std::string::npos)
                                    ? text.substr(start)
                                    : text.substr(start, nl - start);

        if (max_width <= 0 ||
            TextRenderer::measure_line_width(raw, scale) <= max_width) {
            lines.push_back(raw);
        } else {
            std::string current;
            int cur_w = 0;
            std::size_t pos = 0;
            while (pos < raw.size()) {
                const std::size_t token_start = pos;
                const std::uint32_t first_cp = TextRenderer::next_utf8(raw, pos);
                int token_w = glyph_advance_px(first_cp, scale, renderer);

                // Agrupar palabras ASCII consecutivas para no partirlas a mitad
                if (is_ascii_word_char(first_cp)) {
                    while (pos < raw.size()) {
                        std::size_t peek = pos;
                        const std::uint32_t next_cp = TextRenderer::next_utf8(raw, peek);
                        if (!is_ascii_word_char(next_cp)) break;
                        token_w += glyph_advance_px(next_cp, scale, renderer);
                        pos = peek;
                    }
                }

                const std::string token = raw.substr(token_start, pos - token_start);
                const bool forbid_break = is_cjk_no_line_start(first_cp);

                if (!current.empty() && !forbid_break && cur_w + token_w > max_width) {
                    lines.push_back(current);
                    if (first_cp == ' ') {
                        current.clear();
                        cur_w = 0;
                    } else {
                        current = token;
                        cur_w = token_w;
                    }
                } else {
                    current += token;
                    cur_w += token_w;
                }
            }
            if (!current.empty()) {
                lines.push_back(current);
            }
        }

        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return lines;
}

}  // namespace

std::uint32_t TextRenderer::next_utf8(const std::string& text, std::size_t& index) {
    if (index >= text.size()) return 0;
    const unsigned char c0 = static_cast<unsigned char>(text[index]);
    if (c0 < 0x80) {
        ++index;
        return c0;
    }
    if ((c0 & 0xE0) == 0xC0 && index + 1 < text.size()) {
        const std::uint32_t cp =
            ((c0 & 0x1Fu) << 6) | (static_cast<unsigned char>(text[index + 1]) & 0x3Fu);
        index += 2;
        return cp;
    }
    if ((c0 & 0xF0) == 0xE0 && index + 2 < text.size()) {
        const std::uint32_t cp =
            ((c0 & 0x0Fu) << 12) |
            ((static_cast<unsigned char>(text[index + 1]) & 0x3Fu) << 6) |
            (static_cast<unsigned char>(text[index + 2]) & 0x3Fu);
        index += 3;
        return cp;
    }
    if ((c0 & 0xF8) == 0xF0 && index + 3 < text.size()) {
        const std::uint32_t cp =
            ((c0 & 0x07u) << 18) |
            ((static_cast<unsigned char>(text[index + 1]) & 0x3Fu) << 12) |
            ((static_cast<unsigned char>(text[index + 2]) & 0x3Fu) << 6) |
            (static_cast<unsigned char>(text[index + 3]) & 0x3Fu);
        index += 4;
        return cp;
    }
    ++index;
    return '?';
}

int TextRenderer::measure_line_width(const std::string& line, int scale) {
    int width = 0;
    std::size_t i = 0;
    while (i < line.size()) {
        const std::uint32_t cp = next_utf8(line, i);
        width += glyph_advance_px(cp, scale);
    }
    return width;
}

void TextRenderer::draw_text(SDL_Renderer* renderer,
                             const std::string& text,
                             int x,
                             int y,
                             int scale,
                             SDL_Color color,
                             int max_width,
                             bool centered) {
    if (!renderer || text.empty() || scale <= 0) return;

    const std::vector<std::string> lines = wrap_text(text, scale, max_width, renderer);
    const int line_step = (kGlyphHeight + 4) * scale;

    for (std::size_t li = 0; li < lines.size(); ++li) {
        const std::string& line = lines[li];
        int draw_x = x;
        if (centered) {
            draw_x = x - measure_line_width(line, scale) / 2;
        }
        const int draw_y = y + static_cast<int>(li) * line_step;

        std::size_t idx = 0;
        int cursor_x = draw_x;
        while (idx < line.size()) {
            const std::uint32_t cp = next_utf8(line, idx);
            cursor_x += draw_glyph(renderer, cp, cursor_x, draw_y, scale, color);
        }
    }
}

void TextRenderer::draw_text_shadow(SDL_Renderer* renderer,
                                    const std::string& text,
                                    int x,
                                    int y,
                                    int scale,
                                    SDL_Color color,
                                    int max_width,
                                    bool centered) {
    SDL_Color shadow{0, 0, 0, color.a};
    draw_text(renderer, text, x + scale, y + scale, scale, shadow, max_width, centered);
    draw_text(renderer, text, x, y, scale, color, max_width, centered);
}

void TextRenderer::shutdown() {
    CjkFontState& s = cjk_state();
    for (auto& kv : s.cache) {
        if (kv.second.tex) {
            SDL_DestroyTexture(kv.second.tex);
            kv.second.tex = nullptr;
        }
    }
    s.cache.clear();
}

}  // namespace saeko

