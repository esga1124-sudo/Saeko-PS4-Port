#include "day_mode.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "text_renderer.hpp"

namespace saeko {

namespace {

constexpr int kLogicalW = 1280;
constexpr int kLogicalH = 720;
constexpr int kRoomW = 1029;
constexpr int kRoomH = 600;

bool file_exists_rel(const std::string& rel_path) {
    const std::string full = AssetManager::full_path(rel_path);
    std::FILE* f = std::fopen(full.c_str(), "rb");
    if (!f) {
        return false;
    }
    std::fclose(f);
    return true;
}

struct JsonValue {
    enum class Type : std::uint8_t {
        Null = 0,
        Bool,
        Number,
        String,
        Array,
        Object
    };

    Type type = Type::Null;
    bool bool_val = false;
    double num_val = 0.0;
    std::string str_val;
    std::vector<JsonValue> arr_val;
    std::vector<std::pair<std::string, JsonValue>> obj_val;

    const JsonValue* get(const std::string& key) const {
        if (type != Type::Object) {
            return nullptr;
        }
        for (const auto& kv : obj_val) {
            if (kv.first == key) {
                return &kv.second;
            }
        }
        return nullptr;
    }

    std::string as_string(const std::string& fallback = "") const {
        return (type == Type::String) ? str_val : fallback;
    }

    int as_int(int fallback = 0) const {
        return (type == Type::Number) ? static_cast<int>(num_val) : fallback;
    }

    bool as_bool(bool fallback = false) const {
        return (type == Type::Bool) ? bool_val : fallback;
    }
};

class JsonParser {
public:
    JsonParser(const char* data, std::size_t size) : data_(data), size_(size) {}

    bool parse(JsonValue& out) {
        skip_ws();
        if (!parse_value(out, 0)) {
            return false;
        }
        skip_ws();
        return pos_ == size_;
    }

private:
    void skip_ws() {
        while (pos_ < size_) {
            const char c = data_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool match(char expected) {
        skip_ws();
        if (pos_ < size_ && data_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    void append_utf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    bool parse_hex4(std::uint32_t& out) {
        if (pos_ + 4 > size_) {
            return false;
        }
        std::uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = data_[pos_++];
            val <<= 4;

if (c >= '0' && c <= '9') {
val |= static_cast<std::uint32_t>(c - '0');
} else if (c >= 'a' && c <= 'f') {
val |= static_cast<std::uint32_t>(c - 'a' + 10);
} else if (c >= 'A' && c <= 'F') {
val |= static_cast<std::uint32_t>(c - 'A' + 10);
} else {
return false;
}
}
out = val;
return true;
}
bool parse_string(std::string& out) {
skip_ws();
if (pos_ >= size_ || data_[pos_] != '"') {
return false;
}
++pos_;
out.clear();
while (pos_ < size_) {
const char c = data_[pos_++];
if (c == '"') {
return true;
}
if (c == '\\') {
if (pos_ >= size_) {
return false;
}
const char esc = data_[pos_++];
switch (esc) {
case '"': out.push_back('"'); break;
case '\\': out.push_back('\\'); break;
case '/': out.push_back('/'); break;
case 'b': out.push_back('\b'); break;
case 'f': out.push_back('\f'); break;
case 'n': out.push_back('\n'); break;
case 'r': out.push_back('\r'); break;
case 't': out.push_back('\t'); break;
case 'u': {
std::uint32_t cp = 0;
if (!parse_hex4(cp)) {
return false;
}
append_utf8(out, cp);
break;
}
default:
out.push_back(esc);
break;
}
} else {
out.push_back(c);
}
}
return false;
}
bool parse_number(JsonValue& out) {
skip_ws();
const std::size_t start = pos_;
if (pos_ < size_ && data_[pos_] == '-') {
++pos_;
}
bool has_digits = false;
while (pos_ < size_ && std::isdigit(static_cast<unsigned char>(data_[pos_]))) {
has_digits = true;
++pos_;
}
if (pos_ < size_ && data_[pos_] == '.') {
++pos_;
while (pos_ < size_ && std::isdigit(static_cast<unsigned char>(data_[pos_]))) {
has_digits = true;
++pos_;
}
}
if (!has_digits) {
return false;
}
if (pos_ < size_ && (data_[pos_] == 'e' || data_[pos_] == 'E')) {
++pos_;
if (pos_ < size_ && (data_[pos_] == '+' || data_[pos_] == '-')) {
++pos_;
}
bool exp_digits = false;
while (pos_ < size_ && std::isdigit(static_cast<unsigned char>(data_[pos_]))) {
exp_digits = true;
++pos_;
}
if (!exp_digits) {
return false;
}
}
const std::string num_str(data_ + start, pos_ - start);
out.type = JsonValue::Type::Number;
out.num_val = std::strtod(num_str.c_str(), nullptr);
return true;
}
bool parse_value(JsonValue& out, int depth) {
if (depth > 64) {
return false;
}
skip_ws();
if (pos_ >= size_) {
return false;
}
const char c = data_[pos_];
if (c == '"') {
out.type = JsonValue::Type::String;
return parse_string(out.str_val);
}
if (c == '{') {
return parse_object(out, depth + 1);
}
if (c == '[') {
return parse_array(out, depth + 1);
}
if (c == 't' && pos_ + 4 <= size_ && std::string(data_ + pos_, 4) == "true") {
pos_ += 4;
out.type = JsonValue::Type::Bool;
out.bool_val = true;
return true;
}
if (c == 'f' && pos_ + 5 <= size_ && std::string(data_ + pos_, 5) == "false") {
pos_ += 5;
out.type = JsonValue::Type::Bool;
out.bool_val = false;
return true;
}
if (c == 'n' && pos_ + 4 <= size_ && std::string(data_ + pos_, 4) == "null") {
pos_ += 4;
out.type = JsonValue::Type::Null;
return true;
}
if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
return parse_number(out);
}
return false;
}
bool parse_array(JsonValue& out, int depth) {
if (!match('[')) {
return false;
}
out.type = JsonValue::Type::Array;
out.arr_val.clear();
skip_ws();
if (pos_ < size_ && data_[pos_] == ']') {
++pos_;
return true;
}
while (true) {
JsonValue elem;
if (!parse_value(elem, depth)) {
return false;
}
out.arr_val.push_back(std::move(elem));
skip_ws();
if (pos_ < size_ && data_[pos_] == ',') {
++pos_;
continue;
}
return match(']');
}
}
bool parse_object(JsonValue& out, int depth) {
if (!match('{')) {
return false;
}
out.type = JsonValue::Type::Object;
out.obj_val.clear();
skip_ws();
if (pos_ < size_ && data_[pos_] == '}') {
++pos_;
return true;
}
while (true) {
std::string key;
if (!parse_string(key)) {
return false;
}
if (!match(':')) {
return false;
}
JsonValue val;
if (!parse_value(val, depth)) {
return false;
}
out.obj_val.emplace_back(std::move(key), std::move(val));
skip_ws();
if (pos_ < size_ && data_[pos_] == ',') {
++pos_;
continue;
}
return match('}');
}
}
const char* data_ = nullptr;
std::size_t size_ = 0;
std::size_t pos_ = 0;
};
bool load_json_rel(const std::string& rel_path, JsonValue& out) {
    std::string bytes;
    if (!read_file_bytes(AssetManager::full_path(rel_path).c_str(), bytes)) {
        return false;
    }
    JsonParser parser(bytes.data(), bytes.size());
    return parser.parse(out);
}
int parse_int_or(const std::string& s, int fallback) {
if (s.empty()) {
return fallback;
}
char* endptr = nullptr;
const long v = std::strtol(s.c_str(), &endptr, 10);
if (endptr == s.c_str()) {
return fallback;
}
return static_cast<int>(v);
}
std::string resolve_room_bg_path() {
if (file_exists_rel("images/room/background.png")) {
return "images/room/background.png";
}
return "";
}
std::string resolve_room_header_path() {
if (file_exists_rel("images/room/header.png")) {
return "images/room/header.png";
}
return "";
}
}  // namespace
// ---------------------------------------------------------------------------
// CakeCompositor
// ---------------------------------------------------------------------------
void CakeCompositor::reset() {
loaded_ = false;
scene_id_.clear();
last_action_.clear();
loop_scroll_ = 0;
pan_offset_x_ = 0.0f;
layers_.clear();
actions_.clear();
action_ids_.clear();
layer_states_.clear();
note_cache_.clear();
}
bool CakeCompositor::load_scene(AssetManager* assets, const std::string& scene_id) {
reset();
assets_ = assets;
if (!assets_ || scene_id.empty()) {
return false;
}
const std::string cfg_rel = "images/cakes/" + scene_id + "/config.json";
JsonValue root;
if (!load_json_rel(cfg_rel, root) || root.type != JsonValue::Type::Object) {
std::printf("[SAEKO][Cake] Error cargando %s\n", cfg_rel.c_str());
return false;
}
scene_id_ = scene_id;
if (const JsonValue* loop_v = root.get("Loop")) {
loop_scroll_ = loop_v->as_int(0);
}
if (const JsonValue* layers_v = root.get("Layers")) {
if (layers_v->type == JsonValue::Type::Array) {
for (const JsonValue& lj : layers_v->arr_val) {
if (lj.type != JsonValue::Type::Object) continue;
CakeLayerDef layer;
if (const JsonValue* id_v = lj.get("ID")) {
layer.id = id_v->as_string();
}
if (layer.id.empty()) continue;
if (const JsonValue* st_v = lj.get("SubTimeline")) {
layer.sub_timeline = st_v->as_bool(false);
}
if (const JsonValue* vars_v = lj.get("Variants")) {
if (vars_v->type == JsonValue::Type::Array) {
for (const JsonValue& vj : vars_v->arr_val) {
if (vj.type != JsonValue::Type::Object) continue;
CakeLayerVariant var;
if (const JsonValue* vid = vj.get("ID")) {
var.id = vid->as_string();
}
if (var.id.empty()) continue;
if (const JsonValue* ord = vj.get("Order")) {
var.order = ord->as_int(0);
}
if (const JsonValue* spd = vj.get("Speed")) {
var.speed = spd->as_int(0);
}
if (const JsonValue* lp = vj.get("IsLoop")) {
var.is_loop = lp->as_bool(false);
}
layer.variants.push_back(std::move(var));
}
}
}
CakeLayerState st;
st.layer_id = layer.id;
st.sub_timeline = layer.sub_timeline;
layer_states_.push_back(std::move(st));
layers_.push_back(std::move(layer));
}
}
}
if (const JsonValue* actions_v = root.get("Actions")) {
if (actions_v->type == JsonValue::Type::Array) {
for (const JsonValue& aj : actions_v->arr_val) {
if (aj.type != JsonValue::Type::Object) continue;
CakeActionDef act;
if (const JsonValue* id_v = aj.get("ID")) {
act.id = id_v->as_string();
}
if (act.id.empty()) continue;
if (const JsonValue* vars_v = aj.get("Variants")) {
if (vars_v->type == JsonValue::Type::Object) {
for (const auto& kv : vars_v->obj_val) {
act.variants.emplace_back(kv.first, kv.second.as_string());
}
}
}
if (const JsonValue* intro_v = aj.get("Intro")) {
if (intro_v->type == JsonValue::Type::Object) {
for (const auto& kv : intro_v->obj_val) {
act.intro.emplace_back(kv.first, kv.second.as_string());
}
}
}
if (const JsonValue* rt = aj.get("ResetTimeline")) {
act.reset_timeline = rt->as_bool(false);
}
if (const JsonValue* rst = aj.get("ResetSubTimeline")) {
act.reset_sub_timeline = rst->as_bool(false);
}
action_ids_.push_back(act.id);
actions_.push_back(std::move(act));
}
}
}
loaded_ = true;
if (find_action_def("default")) {
apply_action("default");
} else if (!action_ids_.empty()) {
apply_action(action_ids_.at(0));
}
std::printf("[SAEKO][Cake] Escena '%s' cargada (%zu capas, %zu acciones)\n",
scene_id_.c_str(), layers_.size(), actions_.size());
return true;
}
const CakeLayerDef* CakeCompositor::find_layer_def(const std::string& layer_id) const {
for (const CakeLayerDef& l : layers_) {
if (l.id == layer_id) {
return &l;
}
}
return nullptr;
}
const CakeLayerVariant* CakeCompositor::find_variant_def(const std::string& layer_id,
const std::string& variant_id) const {
const CakeLayerDef* l = find_layer_def(layer_id);
if (!l) {
return nullptr;
}
for (const CakeLayerVariant& v : l->variants) {
if (v.id == variant_id) {
return &v;
}
}
return nullptr;
}
const CakeActionDef* CakeCompositor::find_action_def(const std::string& action_id) const {
for (const CakeActionDef& a : actions_) {
if (a.id == action_id) {
return &a;
}
}
return nullptr;
}
CakeLayerState* CakeCompositor::find_layer_state(const std::string& layer_id) {
for (CakeLayerState& st : layer_states_) {
if (st.layer_id == layer_id) {
return &st;
}
}
return nullptr;
}
std::size_t CakeCompositor::active_layer_count() const {
std::size_t count = 0;
for (const CakeLayerState& st : layer_states_) {
if (!st.active_variant.empty()) {
++count;
}
}
return count;
}
void CakeCompositor::set_layer_variant(CakeLayerState& state,
const std::string& variant_id,
const std::string& pending_variant,
bool reset_frame) {
if (variant_id.empty() || variant_id == "none") {
state.active_variant.clear();
state.pending_variant.clear();
state.frame_index = 0;
state.anim_timer = 0.0f;
return;
}
if (!find_variant_def(state.layer_id, variant_id)) {
return;
}
const bool changed = (state.active_variant != variant_id);
state.active_variant = variant_id;
state.pending_variant =
(pending_variant == "none") ? std::string() : pending_variant;
if (changed || reset_frame) {
state.frame_index = 0;
state.anim_timer = 0.0f;
}
}
void CakeCompositor::apply_single_action(const std::string& action_id) {
const CakeActionDef* act = find_action_def(action_id);
if (!act) {
return;
}
for (const auto& kv : act->variants) {
CakeLayerState* st = find_layer_state(kv.first);
if (!st) {
continue;
}
std::string intro_var;
for (const auto& ikv : act->intro) {
if (ikv.first == kv.first) {
intro_var = ikv.second;
break;
}
}
const bool reset_this =
act->reset_timeline || (st->sub_timeline && act->reset_sub_timeline);
if (!intro_var.empty() && intro_var != "none" &&
find_variant_def(kv.first, intro_var)) {
set_layer_variant(*st, intro_var, kv.second, true);
} else {
set_layer_variant(*st, kv.second, "", reset_this);
}
}
for (const auto& ikv : act->intro) {
bool in_variants = false;
for (const auto& kv : act->variants) {
if (kv.first == ikv.first) {
in_variants = true;
break;
}
}
if (!in_variants) {
if (CakeLayerState* st = find_layer_state(ikv.first)) {
set_layer_variant(*st, ikv.second, "", true);
}
}
}
}
bool CakeCompositor::apply_action(const std::string& action_spec) {
if (!loaded_) {
return false;
}
if (action_spec.empty()) {
return apply_action("default");
}
const std::vector<std::string> parts = split_pipe_values(action_spec);
if (parts.empty()) {
return false;
}
for (const std::string& part : parts) {
if (!part.empty()) {
apply_single_action(part);
}
}
last_action_ = action_spec;
return true;
}
const CakeNote* CakeCompositor::get_or_load_note(const std::string& layer_id,
const std::string& variant_id) const {
if (layer_id.empty() || variant_id.empty()) {
return nullptr;
}
const std::string key = layer_id + "/" + variant_id;
auto it = note_cache_.find(key);
if (it != note_cache_.end()) {
return &it->second;
}
CakeNote note;
const std::string base_dir =
"images/cakes/" + scene_id_ + "/" + layer_id + "/" + variant_id + "/";
JsonValue root;
if (load_json_rel(base_dir + "note.json", root) &&
root.type == JsonValue::Type::Object) {
if (const JsonValue* frames_v = root.get("Frames")) {
if (frames_v->type == JsonValue::Type::Array) {
for (const JsonValue& fv : frames_v->arr_val) {
const std::string fname = fv.as_string();
if (!fname.empty()) {
note.frames.push_back(fname);
}
}
}
}
if (const JsonValue* off_v = root.get("Offsets")) {
if (off_v->type == JsonValue::Type::Object) {
for (const auto& kv : off_v->obj_val) {
if (kv.second.type == JsonValue::Type::Array &&
kv.second.arr_val.size() >= 2) {
CakeFrameOffset off;
off.x = kv.second.arr_val.at(0).as_int(0);
off.y = kv.second.arr_val.at(1).as_int(0);
note.offsets[kv.first] = off;
}
}
}
}
}
if (note.frames.empty()) {
const std::string cands[3] = {
variant_id + "_0000.png",
"normal_0000.png",
layer_id + "0000.png"
};
for (const std::string& cand : cands) {
if (file_exists_rel(base_dir + cand)) {
note.frames.push_back(cand);
break;
}
}
}
auto inserted = note_cache_.emplace(key, std::move(note));
return &inserted.first->second;
}
void CakeCompositor::update(float dt) {
if (!loaded_) {
return;
}
if (loop_scroll_ > 0) {
pan_offset_x_ += static_cast<float>(loop_scroll_) * dt;
}
for (CakeLayerState& st : layer_states_) {
if (st.active_variant.empty()) {
continue;
}
const CakeLayerVariant* var = find_variant_def(st.layer_id, st.active_variant);
const CakeNote* note = get_or_load_note(st.layer_id, st.active_variant);
if (!var || !note || note->frames.empty()) {
continue;
}
if (var->speed <= 0 || note->frames.size() <= 1) {
if (!st.pending_variant.empty()) {
st.anim_timer += dt;
if (st.anim_timer >= 0.25f) {
const std::string next_v = st.pending_variant;
set_layer_variant(st, next_v, "", true);
}
}
continue;
}
st.anim_timer += dt;
const float frame_dur = 1.0f / static_cast<float>(var->speed);
while (st.anim_timer >= frame_dur) {
st.anim_timer -= frame_dur;
if (st.frame_index + 1 < note->frames.size()) {
++st.frame_index;
} else if (!st.pending_variant.empty()) {
const std::string next_v = st.pending_variant;
set_layer_variant(st, next_v, "", true);
break;
} else if (var->is_loop) {
st.frame_index = 0;
} else {
st.frame_index = note->frames.size() - 1;
st.anim_timer = 0.0f;
break;
}
}
}
}
void CakeCompositor::render(SDL_Renderer* renderer, int offset_x, int offset_y) const {
if (!loaded_ || !renderer || !assets_) {
return;
}
struct RenderItem {
int order = 0;
std::size_t index = 0;
const CakeLayerState* state = nullptr;
};
std::vector<RenderItem> ordered;
ordered.reserve(layer_states_.size());
for (std::size_t i = 0; i < layer_states_.size(); ++i) {
const CakeLayerState& st = layer_states_.at(i);
if (st.active_variant.empty()) {
continue;
}
const CakeLayerVariant* var = find_variant_def(st.layer_id, st.active_variant);
if (!var) {
continue;
}
ordered.push_back({var->order, i, &st});
}
std::sort(ordered.begin(), ordered.end(), [](const RenderItem& a, const RenderItem& b) {
if (a.order != b.order) return a.order < b.order;
return a.index < b.index;
});
for (const RenderItem& item : ordered) {
const CakeLayerState& st = *item.state;
const CakeNote* note = get_or_load_note(st.layer_id, st.active_variant);
if (!note || note->frames.empty()) {
continue;
}
const std::size_t idx = std::min(st.frame_index, note->frames.size() - 1);
const std::string& frame_name = note->frames.at(idx);
const std::string tex_rel =
"images/cakes/" + scene_id_ + "/" + st.layer_id + "/" +
st.active_variant + "/" + frame_name;
int tex_w = 0;
int tex_h = 0;
SDL_Texture* tex = assets_->load_texture(tex_rel, &tex_w, &tex_h);
if (!tex || tex_w <= 0 || tex_h <= 0) {
continue;
}
int fx = 0;
int fy = 0;
auto off_it = note->offsets.find(frame_name);
if (off_it != note->offsets.end()) {
fx = off_it->second.x;
fy = off_it->second.y;
}
const int scale = (tex_w <= 640 && tex_h <= 360) ? 4 : 1;
int base_x = offset_x + fx * scale;
const int base_y = offset_y + fy * scale;
const int draw_w = tex_w * scale;
const int draw_h = tex_h * scale;
if (loop_scroll_ > 0 && st.layer_id == "bg" && draw_w > 0) {
int scroll = static_cast<int>(pan_offset_x_) % draw_w;
if (scroll < 0) scroll += draw_w;
for (int x = -scroll; x < kLogicalW; x += draw_w) {
SDL_Rect dst{base_x + x, base_y, draw_w, draw_h};
SDL_RenderCopy(renderer, tex, nullptr, &dst);
}
} else {
SDL_Rect dst{base_x, base_y, draw_w, draw_h};
SDL_RenderCopy(renderer, tex, nullptr, &dst);
}
}
}
// ---------------------------------------------------------------------------
// DayMode
// ---------------------------------------------------------------------------
bool DayMode::init(AssetManager* assets, const std::string& language) {
assets_ = assets;
language_ = language.empty() ? "en" : language;
room_bg_path_ = resolve_room_bg_path();
room_header_path_ = resolve_room_header_path();
available_cakes_ = {
"desk-down", "desk-up", "open",
"shop-around", "shop-up", "shop-down",
"shore-up", "shore-down",
"title", "prologue", "ending", "postend"
};
load_speakers_and_faces();
load_items_table();
load_initial_state();
view_ = View::Drawer;
interaction_mode_ = InteractionMode::FreeExplore;
picked_item_id_.clear();
pending_result_ = DrawerSelectionResult{};
cake_cursor_ = 0;
action_cursor_ = 0;
return true;
}
bool DayMode::load_cake(const std::string& scene_id) {
if (!compositor_.load_scene(assets_, scene_id)) {
return false;
}
action_cursor_ = 0;
for (std::size_t i = 0; i < available_cakes_.size(); ++i) {
if (available_cakes_.at(i) == scene_id) {
cake_cursor_ = i;
break;
}
}
return true;
}
bool DayMode::apply_cake_action(const std::string& action_spec) {
return compositor_.apply_action(action_spec);
}
void DayMode::sync_with_game_state(const GameState& state) {
for (const auto& kv : state.survivors) {
for (auto& s : survivors_) {
if (s.face.id == kv.first) {
s.is_present = kv.second;
break;
}
}
}
for (const auto& kv : state.health) {
for (auto& s : survivors_) {
if (s.face.id == kv.first) {
s.health = kv.second;
break;
}
}
}
for (const std::string& id : state.inventory) {
for (auto& it : items_) {
if (it.id == id) {
it.is_present = true;
break;
}
}
}
}
void DayMode::begin_interaction(InteractionMode mode, const GameState& state) {
sync_with_game_state(state);
interaction_mode_ = mode;
picked_item_id_.clear();
pending_result_ = DrawerSelectionResult{};
showing_banter_ = false;
banter_cursor_ = 0;
view_ = View::Drawer;
if (mode == InteractionMode::PickItemAndCharacter) {
drawer_tab_ = DrawerTab::Items;
item_cursor_ = 0;
} else if (mode == InteractionMode::SelectCharacter ||
mode == InteractionMode::JudgeCharacter) {
drawer_tab_ = DrawerTab::Survivors;
survivor_cursor_ = 0;
}
}
DrawerSelectionResult DayMode::consume_selection_result() {
DrawerSelectionResult res = pending_result_;
if (pending_result_.ready) {
pending_result_ = DrawerSelectionResult{};
interaction_mode_ = InteractionMode::FreeExplore;
picked_item_id_.clear();
}
return res;
}
void DayMode::load_speakers_and_faces() {
const std::string sp_path =
AssetManager::full_path("scripts/prod/" + language_ + "/speakers.csv");
load_speakers_csv(sp_path.c_str(), speakers_);
std::vector<FaceEntry> faces;
const std::string fc_path =
AssetManager::full_path("scripts/prod/" + language_ + "/faces.csv");
if (load_faces_csv(fc_path.c_str(), faces)) {
survivors_.clear();
for (const FaceEntry& f : faces) {
if (f.id == "saeko" || f.id == "m" || f.id == "center") continue;
DrawerSurvivor ds;
ds.face = f;
ds.is_present = true;
ds.appeal = 10;
ds.health = 30;
survivors_.push_back(std::move(ds));
}
}
}
bool DayMode::load_items_table() {
const std::string path =
AssetManager::full_path("scripts/prod/" + language_ + "/items.csv");
CsvTable table;
if (!load_csv_table(path.c_str(), table, true)) {
return false;
}
items_.clear();
for (const auto& row : table.rows) {
if (row.size() < 8 || row.at(0).empty()) continue;
DrawerItem item;
item.id = row.at(0);
item.name = row.at(1);
item.left = parse_int_or(row.at(2), 0);
item.top = parse_int_or(row.at(3), 0);
item.right = parse_int_or(row.at(4), 0);
item.bottom = parse_int_or(row.at(5), 0);
item.has_shift_animation = (row.at(6) == "true" || row.at(6) == "1" || row.at(6) == "TRUE");
item.description = row.at(7);
if (row.size() >= 12 && (!row.at(9).empty() || !row.at(11).empty())) {
ItemBanterLine bl;
bl.speaker_1 = row.at(8);
bl.statement_1 = row.at(9);
bl.speaker_2 = row.at(10);
bl.statement_2 = row.at(11);
item.banter.push_back(std::move(bl));
}
if (row.size() >= 13) {
item.appeal = parse_int_or(row.at(12), 0);
}
item.is_present = true;
items_.push_back(std::move(item));
}
return true;
}
bool DayMode::load_initial_state() {
JsonValue root;
if (!load_json_rel("data/initial.json", root) || root.type != JsonValue::Type::Object) {
return false;
}
if (const JsonValue* inv = root.get("Inventory")) {
if (inv->type == JsonValue::Type::Array) {
for (auto& it : items_) it.is_present = false;
for (const JsonValue& entry : inv->arr_val) {
if (entry.type != JsonValue::Type::Object) continue;
const JsonValue* id_v = entry.get("ID");
const JsonValue* pr_v = entry.get("IsPresent");
if (!id_v) continue;
const std::string id = id_v->as_string();
const bool present = pr_v ? pr_v->as_bool(true) : true;
for (auto& it : items_) {
if (it.id == id) {
it.is_present = present;
break;
}
}
}
}
}
if (const JsonValue* surv = root.get("Survivors")) {
if (surv->type == JsonValue::Type::Array) {
for (auto& s : survivors_) s.is_present = false;
for (const JsonValue& entry : surv->arr_val) {
if (entry.type != JsonValue::Type::Object) continue;
const JsonValue* id_v = entry.get("ID");
if (!id_v) continue;
const std::string id = id_v->as_string();
for (auto& s : survivors_) {
if (s.face.id == id) {
if (const JsonValue* pr = entry.get("IsPresent")) s.is_present = pr->as_bool(true);
if (const JsonValue* ap = entry.get("Appeal")) s.appeal = ap->as_int(s.appeal);
if (const JsonValue* hp = entry.get("Health")) s.health = hp->as_int(s.health);
break;
}
}
}
}
}
return true;
}
const SpeakerEntry* DayMode::find_speaker(const std::string& id) const {
for (const SpeakerEntry& sp : speakers_) {
if (sp.id == id) return &sp;
}
return nullptr;
}
std::vector<std::size_t> DayMode::visible_item_indices() const {
std::vector<std::size_t> out;
for (std::size_t i = 0; i < items_.size(); ++i) {
if (items_.at(i).is_present) out.push_back(i);
}
if (out.empty()) {
for (std::size_t i = 0; i < items_.size(); ++i) out.push_back(i);
}
return out;
}
std::vector<std::size_t> DayMode::visible_survivor_indices(bool exclude_rin) const {
std::vector<std::size_t> out;
for (std::size_t i = 0; i < survivors_.size(); ++i) {
const DrawerSurvivor& s = survivors_.at(i);
if (!s.is_present) continue;
if (exclude_rin && s.face.id == "rin") continue;
out.push_back(i);
}
if (out.empty()) {
for (std::size_t i = 0; i < survivors_.size(); ++i) {
if (exclude_rin && survivors_.at(i).face.id == "rin") continue;
out.push_back(i);
}
}
return out;
}
void DayMode::update(float dt, const InputManager& input) {
if (status_timer_ > 0.0f) {
status_timer_ = std::max(0.0f, status_timer_ - dt);
}
view_ = View::Drawer;
update_drawer_view(dt, input);
}
void DayMode::update_cake_view(float dt, const InputManager& input) {
compositor_.update(dt);
if (!available_cakes_.empty()) {
if (input.just_pressed(InputAction::L1)) {
cake_cursor_ = (cake_cursor_ == 0) ? available_cakes_.size() - 1 : cake_cursor_ - 1;
load_cake(available_cakes_.at(cake_cursor_));
} else if (input.just_pressed(InputAction::R1)) {
cake_cursor_ = (cake_cursor_ + 1) % available_cakes_.size();
load_cake(available_cakes_.at(cake_cursor_));
}
}
const auto& acts = compositor_.action_ids();
if (!acts.empty()) {
if (input.just_pressed(InputAction::Up)) {
action_cursor_ = (action_cursor_ == 0) ? acts.size() - 1 : action_cursor_ - 1;
} else if (input.just_pressed(InputAction::Down)) {
action_cursor_ = (action_cursor_ + 1) % acts.size();
} else if (input.just_pressed(InputAction::Confirm)) {
compositor_.apply_action(acts.at(action_cursor_));
}
}
}
void DayMode::update_drawer_view(float /*dt*/, const InputManager& input) {
const bool exclude_rin =
(interaction_mode_ == InteractionMode::SelectCharacter ||
interaction_mode_ == InteractionMode::PickItemAndCharacter ||
interaction_mode_ == InteractionMode::JudgeCharacter);
if (interaction_mode_ == InteractionMode::FreeExplore) {
if (input.just_pressed(InputAction::L1) || input.just_pressed(InputAction::R1)) {
drawer_tab_ = (drawer_tab_ == DrawerTab::Items) ? DrawerTab::Survivors : DrawerTab::Items;
banter_cursor_ = 0;
showing_banter_ = false;
}
}
if (drawer_tab_ == DrawerTab::Items) {
const auto vis = visible_item_indices();
if (!vis.empty()) {
if (item_cursor_ >= vis.size()) item_cursor_ = 0;
if (input.just_pressed(InputAction::Up) || input.just_pressed(InputAction::Left)) {
item_cursor_ = (item_cursor_ == 0) ? vis.size() - 1 : item_cursor_ - 1;
banter_cursor_ = 0;
showing_banter_ = false;
} else if (input.just_pressed(InputAction::Down) || input.just_pressed(InputAction::Right)) {
item_cursor_ = (item_cursor_ + 1) % vis.size();
banter_cursor_ = 0;
showing_banter_ = false;
} else if (input.just_pressed(InputAction::Confirm)) {
const DrawerItem& cur = items_.at(vis.at(item_cursor_));
if (interaction_mode_ == InteractionMode::PickItemAndCharacter) {
picked_item_id_ = cur.id;
drawer_tab_ = DrawerTab::Survivors;
survivor_cursor_ = 0;
} else if (!cur.banter.empty()) {
showing_banter_ = !showing_banter_;
}
}
}
} else {
const auto vis = visible_survivor_indices(exclude_rin);
if (!vis.empty()) {
if (survivor_cursor_ >= vis.size()) survivor_cursor_ = 0;
if (input.just_pressed(InputAction::Up) || input.just_pressed(InputAction::Left)) {
survivor_cursor_ = (survivor_cursor_ == 0) ? vis.size() - 1 : survivor_cursor_ - 1;
} else if (input.just_pressed(InputAction::Down) || input.just_pressed(InputAction::Right)) {
survivor_cursor_ = (survivor_cursor_ + 1) % vis.size();
} else if (input.just_pressed(InputAction::Cancel) &&
interaction_mode_ == InteractionMode::PickItemAndCharacter &&
!picked_item_id_.empty()) {
picked_item_id_.clear();
drawer_tab_ = DrawerTab::Items;
} else if (input.just_pressed(InputAction::Confirm)) {
const DrawerSurvivor& s = survivors_.at(vis.at(survivor_cursor_));
if (interaction_mode_ == InteractionMode::SelectCharacter ||
interaction_mode_ == InteractionMode::JudgeCharacter) {
pending_result_.ready = true;
pending_result_.char_id = s.face.id;
pending_result_.item_id.clear();
} else if (interaction_mode_ == InteractionMode::PickItemAndCharacter &&
!picked_item_id_.empty()) {
pending_result_.ready = true;
pending_result_.char_id = s.face.id;
pending_result_.item_id = picked_item_id_;
}
}
}
}
}
void DayMode::render(SDL_Renderer* renderer) {
if (!renderer) return;
render_drawer_view(renderer);
if (status_timer_ > 0.0f && !status_banner_.empty()) {
TextRenderer::draw_text_shadow(renderer, status_banner_, 24, 16, 2,
SDL_Color{255, 230, 120, 255});
}
}
void DayMode::render_cake_view(SDL_Renderer* renderer) const {
compositor_.render(renderer, 0, 0);
SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
SDL_SetRenderDrawColor(renderer, 10, 10, 18, 190);
SDL_Rect hud{16, kLogicalH - 132, kLogicalW - 32, 116};
SDL_RenderFillRect(renderer, &hud);
const std::string header =
"[DIA / CAKE] Escena: " + compositor_.scene_id() +
"  (L1/R1: cambiar escena | Arriba/Abajo + X: accion | Triangulo: Cajon)";
TextRenderer::draw_text_shadow(renderer, header, 28, kLogicalH - 120, 2,
SDL_Color{220, 235, 255, 255});
const auto& acts = compositor_.action_ids();
if (!acts.empty()) {
const std::size_t cur = std::min(action_cursor_, acts.size() - 1);
const std::string act_line =
"Accion (" + std::to_string(cur + 1) + "/" + std::to_string(acts.size()) +
"): > " + acts.at(cur) + " <   [Activa: " + compositor_.last_action() + "]";
TextRenderer::draw_text_shadow(renderer, act_line, 28, kLogicalH - 82, 2,
SDL_Color{255, 255, 180, 255});
}
}
void DayMode::render_drawer_view(SDL_Renderer* renderer) const {
const int room_x = (kLogicalW - kRoomW) / 2;
const int room_y = 24;
if (!room_bg_path_.empty() && assets_) {
int rw = 0;
int rh = 0;
if (SDL_Texture* bg = assets_->load_texture(room_bg_path_, &rw, &rh)) {
SDL_Rect dst{room_x, room_y, kRoomW, kRoomH};
SDL_RenderCopy(renderer, bg, nullptr, &dst);
}
}
if (!room_header_path_.empty() && assets_) {
int hw = 0;
int hh = 0;
if (SDL_Texture* hdr = assets_->load_texture(room_header_path_, &hw, &hh)) {
SDL_Rect dst{room_x, room_y, hw, hh};
SDL_RenderCopy(renderer, hdr, nullptr, &dst);
}
}
const auto vis_items = visible_item_indices();
const std::size_t active_item_vis =
vis_items.empty() ? 0 : std::min(item_cursor_, vis_items.size() - 1);
for (std::size_t i = 0; i < vis_items.size(); ++i) {
const DrawerItem& it = items_.at(vis_items.at(i));
const bool is_sel = (drawer_tab_ == DrawerTab::Items && i == active_item_vis) ||
(!picked_item_id_.empty() && it.id == picked_item_id_);
const std::string sprite_rel =
"images/room/items/" + it.id + (is_sel ? "_selected.png" : "_normal.png");
int sw = 0;
int sh = 0;
SDL_Texture* tex = assets_ ? assets_->load_texture(sprite_rel, &sw, &sh) : nullptr;
if (!tex && is_sel && assets_) {
tex = assets_->load_texture("images/room/items/" + it.id + "_normal.png", &sw, &sh);
}
if (tex && sw > 0 && sh > 0) {
const int dst_x = (it.left > 0 || it.top > 0)
? (room_x + it.left)
: (room_x + 48 + static_cast<int>(i % 8) * 115);
const int dst_y = (it.left > 0 || it.top > 0)
? (room_y + it.top)
: (room_y + 96 + static_cast<int>(i / 8) * 110);
const int dst_w = (it.right > it.left) ? (it.right - it.left) : sw;
const int dst_h = (it.bottom > it.top) ? (it.bottom - it.top) : sh;
SDL_Rect dst{dst_x, dst_y, dst_w, dst_h};
SDL_RenderCopy(renderer, tex, nullptr, &dst);
}
}
const bool exclude_rin =
(interaction_mode_ == InteractionMode::SelectCharacter ||
interaction_mode_ == InteractionMode::PickItemAndCharacter ||
interaction_mode_ == InteractionMode::JudgeCharacter);
const auto vis_surv = visible_survivor_indices(exclude_rin);
const std::size_t active_surv_vis =
vis_surv.empty() ? 0 : std::min(survivor_cursor_, vis_surv.size() - 1);
for (std::size_t i = 0; i < vis_surv.size(); ++i) {
const DrawerSurvivor& s = survivors_.at(vis_surv.at(i));
const bool is_sel = (drawer_tab_ == DrawerTab::Survivors && i == active_surv_vis);
std::string sd_id = s.face.id;
if (sd_id == "maru" && maru_variant_ == "clothed") {
sd_id = "maru-clothed";
}
const std::string sprite_rel =
"images/room/sd/" + sd_id + (is_sel ? "_selected.png" : "_normal.png");
int sw = 0;
int sh = 0;
SDL_Texture* tex = assets_ ? assets_->load_texture(sprite_rel, &sw, &sh) : nullptr;
if (!tex && is_sel && assets_) {
tex = assets_->load_texture("images/room/sd/" + sd_id + "_normal.png", &sw, &sh);
}
if (tex && sw > 0 && sh > 0) {
const int dst_x = (s.face.left > 0 || s.face.top > 0)
? (room_x + s.face.left)
: (room_x + 70 + static_cast<int>(i % 6) * 145);
const int dst_y = (s.face.left > 0 || s.face.top > 0)
? (room_y + s.face.top)
: (room_y + 340 + static_cast<int>(i / 6) * 90);
SDL_Rect dst{dst_x, dst_y, sw, sh};
SDL_RenderCopy(renderer, tex, nullptr, &dst);
}
}
SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
SDL_SetRenderDrawColor(renderer, 10, 10, 18, 225);
SDL_Rect panel{32, kLogicalH - 188, kLogicalW - 64, 168};
SDL_RenderFillRect(renderer, &panel);
SDL_SetRenderDrawColor(renderer, 180, 185, 210, 235);
SDL_RenderDrawRect(renderer, &panel);
std::string prompt_str;
if (interaction_mode_ == InteractionMode::SelectCharacter) {
prompt_str = "[SELECCIONAR] Elige con quien hablar   |   Cruz (X): Hablar";
} else if (interaction_mode_ == InteractionMode::JudgeCharacter) {
prompt_str = "[SAEKO] Elige a quien tomar del cajon   |   Cruz (X): Confirmar";
} else if (interaction_mode_ == InteractionMode::PickItemAndCharacter) {
if (picked_item_id_.empty()) {
prompt_str = "[OBJETO - PASO 1/2] Elige un objeto del cajon   |   Cruz (X): Seleccionar";
} else {
prompt_str = "[OBJETO - PASO 2/2] Elige a quien darle [" + picked_item_id_ +
"]   |   Cruz (X): Dar   |   Circulo (O): Cambiar objeto";
}
} else {
prompt_str = (drawer_tab_ == DrawerTab::Items)
? "[CAJON] > OBJETOS < | SUPERVIVIENTES  (L1/R1: cambiar pestana | Cruz (X): examinar)"
: "[CAJON] OBJETOS | > SUPERVIVIENTES <  (L1/R1: cambiar pestana)";
}
TextRenderer::draw_text_shadow(renderer, prompt_str, 52, kLogicalH - 176, 2,
SDL_Color{255, 220, 150, 255});
if (drawer_tab_ == DrawerTab::Items && !vis_items.empty()) {
const DrawerItem& cur = items_.at(vis_items.at(active_item_vis));
TextRenderer::draw_text_shadow(renderer, cur.name, 52, kLogicalH - 142, 2,
SDL_Color{255, 255, 130, 255});
if (showing_banter_ && !cur.banter.empty()) {
const ItemBanterLine& bl = cur.banter.at(0);
const std::string line1 = bl.speaker_1 + ": " + bl.statement_1;
const std::string line2 = bl.speaker_2 + ": " + bl.statement_2;
TextRenderer::draw_text_shadow(renderer, line1, 52, kLogicalH - 114, 2,
SDL_Color{215, 240, 255, 255}, kLogicalW - 110);
TextRenderer::draw_text_shadow(renderer, line2, 52, kLogicalH - 82, 2,
SDL_Color{245, 235, 215, 255}, kLogicalW - 110);
} else {
TextRenderer::draw_text_shadow(renderer, cur.description, 52, kLogicalH - 112, 2,
SDL_Color{235, 235, 245, 255}, kLogicalW - 110);
}
} else if (drawer_tab_ == DrawerTab::Survivors && !vis_surv.empty()) {
const DrawerSurvivor& s = survivors_.at(vis_surv.at(active_surv_vis));
SDL_Color col{s.face.r, s.face.g, s.face.b, 255};
const std::string line =
s.face.name + "  |  HP: " + std::to_string(s.health) +
"  |  Appeal: " + std::to_string(s.appeal);
TextRenderer::draw_text_shadow(renderer, line, 52, kLogicalH - 138, 2, col);
}
}
}  // namespace saeko






