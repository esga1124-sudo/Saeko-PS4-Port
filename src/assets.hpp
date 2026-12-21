#include "assets.hpp"

#include <cstdio>
#include <cstring>

// Implementaciones header-only (AGENTS.md 2.2.1: exactamente en un .cpp).
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#pragma clang diagnostic ignored "-Wshadow"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_NO_SIMD
#include <stb/stb_image.h>

#ifndef alloca
#define alloca __builtin_alloca
#endif
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include <stb/stb_vorbis.c>

#pragma clang diagnostic pop

namespace saeko {

namespace {

constexpr const char* kAssetsRoot = "/app0/assets/full_cmp/";
constexpr int kAudioFreq = 44100;
constexpr int kAudioChannels = 2;
constexpr Uint16 kAudioSamples = 2048;

std::int16_t clamp_s16(int sample) {
    if (sample > 32767) {
        return 32767;
    }
    if (sample < -32768) {
        return -32768;
    }
    return static_cast<std::int16_t>(sample);
}

float clamp_unit(float v) {
    if (v < 0.0f) {
        return 0.0f;
    }
    if (v > 1.0f) {
        return 1.0f;
    }
    return v;
}

std::string make_ui_lookup_key(const std::string& group, const std::string& key) {
    std::string combined;
    combined.reserve(group.size() + 1 + key.size());
    combined.append(group);
    combined.push_back('\x1F');
    combined.append(key);
    return combined;
}

}  // namespace

AssetManager::~AssetManager() {
    shutdown();
}

std::string AssetManager::full_path(const std::string& rel_path) {
    if (rel_path.empty()) {
        return kAssetsRoot;
    }
    if (rel_path[0] == '/') {
        return rel_path;
    }
    return std::string(kAssetsRoot) + rel_path;
}

bool AssetManager::init(SDL_Renderer* renderer) {
    renderer_ = renderer;

    const std::string musics_path = full_path("data/musics.csv");
    if (!load_musics_csv(musics_path.c_str(), musics_table_)) {
        std::printf("[SAEKO][Assets] Aviso: no se pudo cargar %s\n",
                    musics_path.c_str());
    } else {
        std::printf("[SAEKO][Assets] data/musics.csv cargado (%zu pistas)\n",
                    musics_table_.size());
    }

    SDL_AudioSpec desired{};
    desired.freq = kAudioFreq;
    desired.format = AUDIO_S16SYS;
    desired.channels = kAudioChannels;
    desired.samples = kAudioSamples;
    desired.callback = &AssetManager::audio_callback;
    desired.userdata = this;

    SDL_AudioSpec obtained{};
    audio_device_ = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
    if (audio_device_ == 0) {
        std::printf("[SAEKO][Assets] Aviso: SDL_OpenAudioDevice fallo (%s)\n",
                    SDL_GetError());
    } else {
        SDL_PauseAudioDevice(audio_device_, 0);
        std::printf("[SAEKO][Assets] Audio abierto: %d Hz, %d ch\n",
                    obtained.freq, obtained.channels);
    }

    return renderer_ != nullptr;
}

void AssetManager::shutdown() {
    stop_music();
    if (audio_device_ != 0) {
        SDL_CloseAudioDevice(audio_device_);
        audio_device_ = 0;
    }
    clear_fx_cache();
    clear_textures();
    ui_texts_.clear();
    ui_texts_en_.clear();
    ui_lang_.clear();
    renderer_ = nullptr;
}

SDL_Texture* AssetManager::load_texture(const std::string& rel_path,
                                        int* out_w,
                                        int* out_h) {
    auto it = textures_.find(rel_path);
    if (it != textures_.end()) {
        if (out_w) {
            *out_w = it->second.width;
        }
        if (out_h) {
            *out_h = it->second.height;
        }
        return it->second.tex;
    }

    if (!renderer_) {
        return nullptr;
    }

    if (textures_.size() >= 350) {
        clear_textures();
    }

    const std::string path = full_path(rel_path);
    std::string bytes;
    if (!read_file_bytes(path.c_str(), bytes)) {
        return nullptr;
    }

    int w = 0;
    int h = 0;
    int comp = 0;
    unsigned char* pixels = stbi_load_from_memory(
        reinterpret_cast<const unsigned char*>(bytes.data()),
        static_cast<int>(bytes.size()), &w, &h, &comp, 4);
    if (!pixels) {
        std::printf("[SAEKO][Assets] stbi_load fallo en %s: %s\n",
                    path.c_str(), stbi_failure_reason());
        return nullptr;
    }

    const int total_pixels = w * h;
    for (int i = 0; i < total_pixels; ++i) {
        if (pixels[i * 4 + 3] == 0) {
            pixels[i * 4 + 0] = 0;
            pixels[i * 4 + 1] = 0;
            pixels[i * 4 + 2] = 0;
        }
    }

    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
        pixels, w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32);
    if (!surface) {
        std::printf("[SAEKO][Assets] SDL_CreateRGBSurfaceWithFormatFrom fallo (%s): %s\n",
                    path.c_str(), SDL_GetError());
        stbi_image_free(pixels);
        return nullptr;
    }

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surface);
    SDL_FreeSurface(surface);
    stbi_image_free(pixels);

    if (!tex) {
        std::printf("[SAEKO][Assets] SDL_CreateTextureFromSurface fallo (%s): %s\n",
                    path.c_str(), SDL_GetError());
        return nullptr;
    }

    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);

    TextureEntry entry;
    entry.tex = tex;
    entry.width = w;
    entry.height = h;
    textures_[rel_path] = entry;

    if (out_w) {
        *out_w = w;
    }
    if (out_h) {
        *out_h = h;
    }
    return tex;
}

void AssetManager::unload_texture(const std::string& rel_path) {
    auto it = textures_.find(rel_path);
    if (it == textures_.end()) {
        return;
    }
    if (it->second.tex) {
        SDL_DestroyTexture(it->second.tex);
    }
    textures_.erase(it);
}

void AssetManager::clear_textures() {
    for (auto& kv : textures_) {
        if (kv.second.tex) {
            SDL_DestroyTexture(kv.second.tex);
        }
    }
    textures_.clear();
}

const MusicEntry* AssetManager::find_music_entry(const std::string& scene,
                                                 const std::string& id) const {
    for (const MusicEntry& entry : musics_table_) {
        if (entry.scene == scene && entry.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

bool AssetManager::play_music(const std::string& scene,
                              const std::string& id,
                              bool loop) {
    stop_music();
    if (audio_device_ == 0 || scene.empty() || id.empty()) {
        return false;
    }

    const std::string rel = "musics/" + scene + "/" + id + ".ogg";
    const std::string path = full_path(rel);
    std::string raw_ogg;
    if (!read_file_bytes(path.c_str(), raw_ogg)) {
        return false;
    }

    int err = 0;
    stb_vorbis* vorbis = stb_vorbis_open_memory(
        reinterpret_cast<const unsigned char*>(raw_ogg.data()),
        static_cast<int>(raw_ogg.size()), &err, nullptr);
    if (!vorbis) {
        std::printf("[SAEKO][Audio] stb_vorbis_open_memory fallo (%s): err=%d\n",
                    path.c_str(), err);
        return false;
    }

    const stb_vorbis_info info = stb_vorbis_get_info(vorbis);
    std::uint32_t loop_start = 0;
    std::uint32_t loop_end = 0;
    if (const MusicEntry* meta = find_music_entry(scene, id)) {
        if (meta->loop_ends_at > meta->loop_begins_at) {
            loop_start = static_cast<std::uint32_t>(
                meta->loop_begins_at * static_cast<double>(info.sample_rate));
            loop_end = static_cast<std::uint32_t>(
                meta->loop_ends_at * static_cast<double>(info.sample_rate));
        }
    }

    SDL_LockAudioDevice(audio_device_);
    music_bytes_ = std::move(raw_ogg);
    music_vorbis_ = vorbis;
    music_sample_rate_ = static_cast<std::uint32_t>(info.sample_rate);
    music_frame_pos_ = 0;
    music_loop_start_frame_ = loop_start;
    music_loop_end_frame_ = loop_end;
    music_loop_ = loop;
    music_playing_ = true;
    SDL_UnlockAudioDevice(audio_device_);
    return true;
}

void AssetManager::stop_music() {
    if (audio_device_ != 0) {
        SDL_LockAudioDevice(audio_device_);
    }
    music_playing_ = false;
    if (music_vorbis_) {
        stb_vorbis_close(music_vorbis_);
        music_vorbis_ = nullptr;
    }
    music_bytes_.clear();
    music_frame_pos_ = 0;
    music_loop_start_frame_ = 0;
    music_loop_end_frame_ = 0;
    if (audio_device_ != 0) {
        SDL_UnlockAudioDevice(audio_device_);
    }
}

void AssetManager::set_music_volume(float volume) {
    if (audio_device_ != 0) {
        SDL_LockAudioDevice(audio_device_);
    }
    music_volume_ = clamp_unit(volume);
    if (audio_device_ != 0) {
        SDL_UnlockAudioDevice(audio_device_);
    }
}

const SfxBuffer* AssetManager::load_fx_buffer(const std::string& rel_path) {
    auto it = fx_cache_.find(rel_path);
    if (it != fx_cache_.end()) {
        return &it->second;
    }

    const std::string path = full_path(rel_path);
    std::string raw_ogg;
    if (!read_file_bytes(path.c_str(), raw_ogg)) {
        return nullptr;
    }

    int channels = 0;
    int sample_rate = 0;
    short* decoded = nullptr;
    const int frames = stb_vorbis_decode_memory(
        reinterpret_cast<const unsigned char*>(raw_ogg.data()),
        static_cast<int>(raw_ogg.size()), &channels, &sample_rate, &decoded);
    if (frames <= 0 || !decoded) {
        std::printf("[SAEKO][Audio] stb_vorbis_decode_memory fallo en %s\n",
                    path.c_str());
        return nullptr;
    }

    SfxBuffer buf;
    const std::size_t frame_count = static_cast<std::size_t>(frames);
    if (channels == 2) {
        buf.pcm.assign(decoded, decoded + frame_count * 2);
    } else if (channels == 1) {
        buf.pcm.resize(frame_count * 2);
        for (std::size_t i = 0; i < frame_count; ++i) {
            buf.pcm[i * 2] = decoded[i];
            buf.pcm[i * 2 + 1] = decoded[i];
        }
    } else {
        buf.pcm.resize(frame_count * 2);
        for (std::size_t i = 0; i < frame_count; ++i) {
            buf.pcm[i * 2] = decoded[i * static_cast<std::size_t>(channels)];
            buf.pcm[i * 2 + 1] = decoded[i * static_cast<std::size_t>(channels) + 1];
        }
    }
    std::free(decoded);

    auto inserted = fx_cache_.emplace(rel_path, std::move(buf));
    return &inserted.first->second;
}

bool AssetManager::play_fx(const std::string& name) {
    if (audio_device_ == 0 || name.empty()) {
        return false;
    }

    std::string rel;
    if (name == "swallow") {
        // Carpeta fx/swallow/swallow_1..7.ogg (tools/FORMATS.md 5.6).
        const std::uint32_t idx = (swallow_counter_ % 7u) + 1u;
        ++swallow_counter_;
        rel = "fx/swallow/swallow_" + std::to_string(idx) + ".ogg";
    } else {
        rel = "fx/" + name + ".ogg";
    }

    const SfxBuffer* buf = load_fx_buffer(rel);
    if (!buf || buf->pcm.empty()) {
        return false;
    }

    SDL_LockAudioDevice(audio_device_);
    std::size_t slot = 0;
    bool found = false;
    for (std::size_t i = 0; i < kMaxSfxVoices; ++i) {
        if (!sfx_voices_[i].active) {
            slot = i;
            found = true;
            break;
        }
    }
    if (!found) {
        slot = 0;
    }
    sfx_voices_[slot].buffer = buf;
    sfx_voices_[slot].sample_pos = 0;
    sfx_voices_[slot].active = true;
    SDL_UnlockAudioDevice(audio_device_);
    return true;
}

void AssetManager::clear_fx_cache() {
    if (audio_device_ != 0) {
        SDL_LockAudioDevice(audio_device_);
    }
    for (std::size_t i = 0; i < kMaxSfxVoices; ++i) {
        sfx_voices_[i].active = false;
        sfx_voices_[i].buffer = nullptr;
        sfx_voices_[i].sample_pos = 0;
    }
    fx_cache_.clear();
    if (audio_device_ != 0) {
        SDL_UnlockAudioDevice(audio_device_);
    }
}

void AssetManager::set_fx_volume(float volume) {
    if (audio_device_ != 0) {
        SDL_LockAudioDevice(audio_device_);
    }
    fx_volume_ = clamp_unit(volume);
    if (audio_device_ != 0) {
        SDL_UnlockAudioDevice(audio_device_);
    }
}

void SDLCALL AssetManager::audio_callback(void* userdata, Uint8* stream, int len) {
    std::memset(stream, 0, static_cast<std::size_t>(len));
    auto* self = static_cast<AssetManager*>(userdata);
    if (!self || len <= 0) {
        return;
    }
    const int num_frames = len / (static_cast<int>(sizeof(std::int16_t)) * kAudioChannels);
    self->mix_audio(reinterpret_cast<std::int16_t*>(stream), num_frames);
}

void AssetManager::mix_audio(std::int16_t* out, int num_frames) {
    if (num_frames <= 0) {
        return;
    }

    // 1. Mezclar musica en streaming.
    if (music_playing_ && music_vorbis_) {
        std::int16_t temp[kAudioSamples * kAudioChannels];
        int frames_written = 0;
        int safety_loops = 0;
        while (frames_written < num_frames && music_playing_ && safety_loops++ < 16) {
            int chunk = num_frames - frames_written;
            if (chunk > kAudioSamples) {
                chunk = kAudioSamples;
            }
            if (music_loop_ && music_loop_end_frame_ > music_loop_start_frame_ &&
                music_frame_pos_ + static_cast<std::uint32_t>(chunk) > music_loop_end_frame_) {
                if (music_frame_pos_ < music_loop_end_frame_) {
                    chunk = static_cast<int>(music_loop_end_frame_ - music_frame_pos_);
                } else {
                    stb_vorbis_seek_frame(music_vorbis_, music_loop_start_frame_);
                    music_frame_pos_ = music_loop_start_frame_;
                }
            }

            const int decoded = stb_vorbis_get_samples_short_interleaved(
                music_vorbis_, kAudioChannels, temp, chunk * kAudioChannels);
            if (decoded > 0) {
                const int samples = decoded * kAudioChannels;
                for (int i = 0; i < samples; ++i) {
                    const int scaled = static_cast<int>(
                        static_cast<float>(temp[i]) * music_volume_);
                    const int dst_idx = frames_written * kAudioChannels + i;
                    out[dst_idx] = clamp_s16(static_cast<int>(out[dst_idx]) + scaled);
                }
                frames_written += decoded;
                music_frame_pos_ += static_cast<std::uint32_t>(decoded);
            }

            if (decoded < chunk) {
                if (music_loop_) {
                    const std::uint32_t target =
                        (music_loop_end_frame_ > music_loop_start_frame_)
                            ? music_loop_start_frame_
                            : 0u;
                    stb_vorbis_seek_frame(music_vorbis_, target);
                    music_frame_pos_ = target;
                    if (decoded == 0) {
                        break;
                    }
                } else {
                    music_playing_ = false;
                }
            } else if (music_loop_ &&
                       music_loop_end_frame_ > music_loop_start_frame_ &&
                       music_frame_pos_ >= music_loop_end_frame_) {
                stb_vorbis_seek_frame(music_vorbis_, music_loop_start_frame_);
                music_frame_pos_ = music_loop_start_frame_;
            }
        }
    }

    // 2. Mezclar voces de SFX activas.
    for (std::size_t v = 0; v < kMaxSfxVoices; ++v) {
        ActiveSfxVoice& voice = sfx_voices_[v];
        if (!voice.active || !voice.buffer) {
            continue;
        }
        const std::vector<std::int16_t>& pcm = voice.buffer->pcm;
        const std::size_t total_samples = pcm.size();
        const std::size_t max_samples = static_cast<std::size_t>(num_frames) * kAudioChannels;
        std::size_t i = 0;
        while (i < max_samples && voice.sample_pos < total_samples) {
            const int scaled = static_cast<int>(
                static_cast<float>(pcm[voice.sample_pos]) * fx_volume_);
            out[i] = clamp_s16(static_cast<int>(out[i]) + scaled);
            ++i;
            ++voice.sample_pos;
        }
        if (voice.sample_pos >= total_samples) {
            voice.active = false;
            voice.buffer = nullptr;
            voice.sample_pos = 0;
        }
    }
}

bool AssetManager::load_ui_language(const std::string& lang) {
    const std::string target = lang.empty() ? "en" : lang;

    if (ui_texts_en_.empty()) {
        std::vector<UiEntry> en_entries;
        const std::string en_path = full_path("scripts/prod/en/ui.csv");
        if (load_ui_csv(en_path.c_str(), en_entries)) {
            ui_texts_en_.reserve(en_entries.size());
            for (const UiEntry& entry : en_entries) {
                if (!entry.text.empty()) {
                    ui_texts_en_[make_ui_lookup_key(entry.group, entry.key)] = entry.text;
                }
            }
        }
    }

    if (ui_lang_ == target && !ui_texts_.empty()) {
        return true;
    }

    ui_lang_ = target;
    ui_texts_.clear();

    if (target == "en") {
        ui_texts_ = ui_texts_en_;
        std::printf("[SAEKO][Assets] ui.csv cacheado para 'en' (%zu entradas)\n",
                    ui_texts_.size());
        return !ui_texts_.empty();
    }

    std::vector<UiEntry> entries;
    const std::string path = full_path("scripts/prod/" + target + "/ui.csv");
    if (!load_ui_csv(path.c_str(), entries)) {
        std::printf("[SAEKO][Assets] Aviso: no se pudo cargar %s; usando fallback 'en'\n",
                    path.c_str());
        return false;
    }

    ui_texts_.reserve(entries.size());
    for (const UiEntry& entry : entries) {
        if (!entry.text.empty()) {
            ui_texts_[make_ui_lookup_key(entry.group, entry.key)] = entry.text;
        }
    }

    std::printf("[SAEKO][Assets] ui.csv cacheado para '%s' (%zu entradas)\n",
                target.c_str(), ui_texts_.size());
    return true;
}

std::string AssetManager::ui_text(const std::string& group,
                                  const std::string& key,
                                  const std::string& fallback) const {
    const std::string lookup = make_ui_lookup_key(group, key);

    auto it = ui_texts_.find(lookup);
    if (it != ui_texts_.end() && !it->second.empty()) {
        return it->second;
    }

    auto it_en = ui_texts_en_.find(lookup);
    if (it_en != ui_texts_en_.end() && !it_en->second.empty()) {
        return it_en->second;
    }

    return fallback;
}

}  // namespace saeko



