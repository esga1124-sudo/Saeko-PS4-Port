#pragma once

// assets.hpp - Carga de texturas PNG (stb_image) y audio OGG (stb_vorbis + SDL2)
// desde /app0/assets/full_cmp/ para SAEKO (PS4).
//
// Reglas (AGENTS.md 2.2.1 y 3.2):
//   - Solo usa /app0/assets/full_cmp/ (lectura).
//   - Sin SDL2_mixer, libpng, libogg ni libvorbis (ausentes en el toolchain).
//   - Carga perezosa y cache por ruta para controlar memoria en PS4.

#include <SDL2/SDL.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "csv_parser.hpp"

struct stb_vorbis;

namespace saeko {

struct TextureEntry {
    SDL_Texture* tex = nullptr;
    int width = 0;
    int height = 0;
};

struct SfxBuffer {
    std::vector<std::int16_t> pcm;  // Estereo interleaved 44100 Hz S16
};

struct ActiveSfxVoice {
    const SfxBuffer* buffer = nullptr;
    std::size_t sample_pos = 0;  // Indice en std::int16_t (2 por frame)
    bool active = false;
};

class AssetManager {
public:
    AssetManager() = default;
    ~AssetManager();

    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    // Inicializa renderer, carga data/musics.csv y abre el dispositivo de audio SDL2.
    bool init(SDL_Renderer* renderer);
    void shutdown();

    // Construye ruta absoluta bajo /app0/assets/full_cmp/.
    static std::string full_path(const std::string& rel_path);

    // Carga (o devuelve de cache) un PNG relativo a full_cmp/ (ej. "images/night/room.png").
    SDL_Texture* load_texture(const std::string& rel_path,
                              int* out_w = nullptr,
                              int* out_h = nullptr);
    void unload_texture(const std::string& rel_path);
    void clear_textures();

    // Musica OGG con soporte de bucle por rango (data/musics.csv) y fallback directo.
    bool play_music(const std::string& scene, const std::string& id, bool loop = true);
    void stop_music();
    void set_music_volume(float volume);  // 0.0f .. 1.0f

    // Efectos de sonido OGG (fx/<name>.ogg y caso especial fx/swallow/swallow_1..7.ogg).
    bool play_fx(const std::string& name);
    void clear_fx_cache();
    void set_fx_volume(float volume);  // 0.0f .. 1.0f

    // Cache de textos de interfaz (scripts/prod/<lang>/ui.csv con fallback a "en").
    bool load_ui_language(const std::string& lang);
    std::string ui_text(const std::string& group,
                        const std::string& key,
                        const std::string& fallback = "") const;

    std::size_t cached_texture_count() const { return textures_.size(); }
    bool audio_ready() const { return audio_device_ != 0; }

private:
    static void SDLCALL audio_callback(void* userdata, Uint8* stream, int len);
    void mix_audio(std::int16_t* out, int num_frames);
    const MusicEntry* find_music_entry(const std::string& scene,
                                       const std::string& id) const;
    const SfxBuffer* load_fx_buffer(const std::string& rel_path);

    SDL_Renderer* renderer_ = nullptr;
    std::unordered_map<std::string, TextureEntry> textures_;
    std::vector<MusicEntry> musics_table_;

    SDL_AudioDeviceID audio_device_ = 0;

    // Estado de musica en streaming (protegido con SDL_LockAudioDevice).
    std::string music_bytes_;
    stb_vorbis* music_vorbis_ = nullptr;
    std::uint32_t music_sample_rate_ = 44100;
    std::uint32_t music_frame_pos_ = 0;
    std::uint32_t music_loop_start_frame_ = 0;
    std::uint32_t music_loop_end_frame_ = 0;
    bool music_loop_ = true;
    bool music_playing_ = false;
    float music_volume_ = 0.8f;

    // Cache de SFX y voces activas.
    static constexpr std::size_t kMaxSfxVoices = 8;
    std::unordered_map<std::string, SfxBuffer> fx_cache_;
    ActiveSfxVoice sfx_voices_[kMaxSfxVoices] = {};
    float fx_volume_ = 0.9f;
    std::uint32_t swallow_counter_ = 0;

    // Cache de textos de UI por clave compuesta "grupo\x1Fclave".
    std::string ui_lang_;
    std::unordered_map<std::string, std::string> ui_texts_;
    std::unordered_map<std::string, std::string> ui_texts_en_;
};

}  // namespace saeko



