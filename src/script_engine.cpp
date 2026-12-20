#include "script_engine.hpp"
#include <cstdio>
#include <cstdio>
#include "assets.hpp"
#include "trophy_system.hpp"
namespace saeko {
namespace {
int parse_int(const std::string& s, int fallback) {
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
float parse_float(const std::string& s, float fallback) {
if (s.empty()) {
return fallback;
}
char* endptr = nullptr;
const float v = std::strtof(s.c_str(), &endptr);
if (endptr == s.c_str()) {
return fallback;
}
return v;
}
}  // namespace
void GameState::reset_defaults() {
flags.clear();
talked_to.clear();
known_characters.clear();
survivors.clear();
health.clear();
inventory.clear();
objects.clear();
variants.clear();
achievements.clear();
first_time_seen.clear();
chapter = 1;
saeko_size = 0;
undead = false;
}
bool GameState::is_survived(const std::string& id) const {
auto it = survivors.find(id);
return it != survivors.end() && it->second;
}
bool GameState::has_flag(const std::string& name, int expected) const {
auto it = flags.find(name);
if (it == flags.end()) {
return expected == 0;
}
return it->second == expected;
}
void ScriptEngine::set_speakers(const std::vector<SpeakerEntry>& speakers) {
speaker_ids_.clear();
for (const SpeakerEntry& sp : speakers) {
speaker_ids_.insert(sp.id);
}
}
bool ScriptEngine::load_script(const std::string& rel_path, GameState& /*state*/) {
const std::string full = AssetManager::full_path(rel_path);
if (!load_script_csv(full.c_str(), commands_)) {
std::printf("[SAEKO][Script] Error cargando guion: %s\n", full.c_str());
return false;
}
script_path_ = rel_path;
pc_ = 0;
current_skit_.clear();
current_skit_index_ = 0;
build_indices();
std::printf("[SAEKO][Script] Cargado %s (%zu comandos)\n",
rel_path.c_str(), commands_.size());
return true;
}
void ScriptEngine::build_indices() {
skit_positions_.clear();
skit_to_index_.clear();
if_else_or_end_.clear();
else_to_end_.clear();
struct IfEntry {
std::string id;
std::size_t if_idx = 0;
std::size_t else_idx = static_cast<std::size_t>(-1);
};
std::vector<IfEntry> stack;
for (std::size_t i = 0; i < commands_.size(); ++i) {
const ScriptCommand& cmd = commands_.at(i);
if (cmd.token == "skit" && !cmd.args.empty()) {
skit_positions_.push_back(i);
skit_to_index_[cmd.args.at(0)] = i;
} else if (cmd.token == "if" && !cmd.args.empty()) {
stack.push_back({cmd.args.at(0), i, static_cast<std::size_t>(-1)});
} else if (cmd.token == "else" && !cmd.args.empty()) {
if (!stack.empty() && stack.back().id == cmd.args.at(0)) {
stack.back().else_idx = i;
if_else_or_end_[stack.back().if_idx] = i;
}
} else if (cmd.token == "end" && !cmd.args.empty()) {
if (!stack.empty() && stack.back().id == cmd.args.at(0)) {
const IfEntry top = stack.back();
stack.pop_back();
if (top.else_idx != static_cast<std::size_t>(-1)) {
else_to_end_[top.else_idx] = i;
} else {
if_else_or_end_[top.if_idx] = i;
}
}
}
}
}
bool ScriptEngine::evaluate_if(const ScriptCommand& cmd, GameState& state) const {
if (cmd.args.size() < 3) {
return false;
}
const std::string& cond = cmd.args.at(1);
const std::string& arg1 = cmd.args.at(2);
const std::string arg2 = (cmd.args.size() >= 4) ? cmd.args.at(3) : "";
if (cond == "survived") {
return state.is_survived(arg1);
}
if (cond == "killed") {
return !state.is_survived(arg1);
}
if (cond == "talked_to") {
return state.talked_to.find(arg1) != state.talked_to.end();
}
if (cond == "flag") {
const int expected = arg2.empty() ? 1 : parse_int(arg2, 1);
return state.has_flag(arg1, expected);
}
if (cond == "has_object") {
return state.objects.find(arg1) != state.objects.end();
}
if (cond == "first_time") {
const bool is_first =
state.first_time_seen.find(arg1) == state.first_time_seen.end();
state.first_time_seen.insert(arg1);
return is_first;
}
return false;
}
bool ScriptEngine::jump_to(const std::string& target) {
if (target == "origin") {
pc_ = 0;
return true;
}
if (target == "back") {
pc_ = current_skit_index_;
return true;
}
if (target == "next") {
for (std::size_t pos : skit_positions_) {
if (pos > current_skit_index_) {
pc_ = pos;
return true;
}
}
pc_ = commands_.size();
return true;
}
for (std::size_t i = current_skit_index_; i < commands_.size(); ++i) {
const ScriptCommand& c = commands_.at(i);
if (c.token == "skit" && i > current_skit_index_) {
break;
}
if (c.token == "label" && c.args.size() >= 2 && c.args.at(1) == target) {
pc_ = i + 1;
return true;
}
}
for (std::size_t i = 0; i < commands_.size(); ++i) {
const ScriptCommand& c = commands_.at(i);
if (c.token == "label" && c.args.size() >= 2 && c.args.at(1) == target) {
pc_ = i + 1;
return true;
}
}
auto it = skit_to_index_.find(target);
if (it != skit_to_index_.end()) {
pc_ = it->second;
return true;
}
return false;
}
bool ScriptEngine::select_choice(const std::string& choice_id) {
for (std::size_t i = current_skit_index_; i < commands_.size(); ++i) {
const ScriptCommand& c = commands_.at(i);
if (c.token == "skit" && i > current_skit_index_) {
break;
}
if (c.token == "label" && c.args.size() >= 2 &&
c.args.at(0) == current_skit_ && c.args.at(1) == choice_id) {
pc_ = i + 1;
return true;
}
}
for (std::size_t i = current_skit_index_; i < commands_.size(); ++i) {
const ScriptCommand& c = commands_.at(i);
if (c.token == "skit" && i > current_skit_index_) {
break;
}
if (c.token == "label" && c.args.size() >= 2 &&
c.args.at(0) == current_skit_ && c.args.at(1) == "other") {
pc_ = i + 1;
return true;
}
}
return jump_to(choice_id);
}
bool ScriptEngine::select_pick_choice(const std::string& char_id, const std::string& item_id) {
const std::pair<std::string, std::string> patterns[] = {
{char_id, item_id},
{char_id, "other"},
{"other", item_id},
{"other", "other"}
};
for (const auto& pat : patterns) {
for (std::size_t i = current_skit_index_; i < commands_.size(); ++i) {
const ScriptCommand& c = commands_.at(i);
if (c.token == "skit" && i > current_skit_index_) {
break;
}
if (c.token == "label" && c.args.size() >= 3 &&
c.args.at(0) == current_skit_ &&
c.args.at(1) == pat.first &&
c.args.at(2) == pat.second) {
pc_ = i + 1;
return true;
}
}
}
return select_choice(char_id);
}
void ScriptEngine::apply_state_command(const ScriptCommand& cmd, GameState& state) {
const std::string& tok = cmd.token;
if (tok == "flag" && !cmd.args.empty()) {
const int val = (cmd.args.size() >= 2) ? parse_int(cmd.args.at(1), 1) : 1;
state.flags[cmd.args.at(0)] = val;
} else if (tok == "item" && cmd.args.size() >= 2) {
if (cmd.args.at(0) == "add") {
state.inventory.insert(cmd.args.at(1));
} else if (cmd.args.at(0) == "remove") {
state.inventory.erase(cmd.args.at(1));
}
} else if (tok == "object" && cmd.args.size() >= 2) {
if (cmd.args.at(0) == "add") {
state.objects.insert(cmd.args.at(1)); if (state.objects.size() >= 10) TrophySystem::unlock("OWN_ALL_OBJECTS");
}
} else if (tok == "survivor" && cmd.args.size() >= 2) {
if (cmd.args.at(0) == "add") {
state.survivors[cmd.args.at(1)] = true;
} else if (cmd.args.at(0) == "remove") {
state.survivors[cmd.args.at(1)] = false;
}
} else if (tok == "health" && cmd.args.size() >= 2) {
state.health[cmd.args.at(0)] += parse_int(cmd.args.at(1), 0);
} else if (tok == "know" && !cmd.args.empty()) {
state.known_characters.insert(cmd.args.at(0));
} else if (tok == "achieve" && !cmd.args.empty()) {
state.achievements.insert(cmd.args.at(0)); TrophySystem::unlock(cmd.args.at(0));
} else if (tok == "chapter" && !cmd.args.empty()) {
state.chapter = parse_int(cmd.args.at(0), state.chapter);
} else if (tok == "size" && !cmd.args.empty()) {
state.saeko_size = parse_int(cmd.args.at(0), state.saeko_size);
} else if (tok == "undead") {
state.undead = true;
} else if (tok == "variant" && cmd.args.size() >= 2) {
state.variants[cmd.args.at(0)] = cmd.args.at(1);
}
}
ScriptStep ScriptEngine::step(GameState& state) {
while (pc_ < commands_.size()) {
const std::size_t idx = pc_++;
const ScriptCommand& cmd = commands_.at(idx);
const std::string& tok = cmd.token;
if (tok == "skit") {
if (!cmd.args.empty()) {
current_skit_ = cmd.args.at(0);
current_skit_index_ = idx;
}
continue;
}
if (tok == "label" || tok == "end") {
continue;
}
if (tok == "if") {
if (!evaluate_if(cmd, state)) {
auto it = if_else_or_end_.find(idx);
if (it != if_else_or_end_.end()) {
pc_ = it->second + 1;
}
}
continue;
}
if (tok == "else") {
auto it = else_to_end_.find(idx);
if (it != else_to_end_.end()) {
pc_ = it->second + 1;
}
continue;
}
if (tok == "jump" && !cmd.args.empty()) {
jump_to(cmd.args.at(0));
continue;
}
if (tok == "flag" || tok == "item" || tok == "object" ||
tok == "survivor" || tok == "health" || tok == "know" ||
tok == "achieve" || tok == "chapter" || tok == "size" ||
tok == "undead" || tok == "variant") {
apply_state_command(cmd, state);
continue;
}
if (tok == "select") {
ScriptStep out;
out.kind = ScriptStep::Kind::SelectCharacter;
out.cmd = &cmd;
return out;
}
if (tok == "pick") {
ScriptStep out;
out.kind = ScriptStep::Kind::PickItemAndCharacter;
out.cmd = &cmd;
return out;
}
if (tok == "judge") {
ScriptStep out;
out.kind = ScriptStep::Kind::JudgeCharacter;
out.cmd = &cmd;
return out;
}
if (tok == "s") {
ScriptStep out;
out.kind = ScriptStep::Kind::Dialogue;
out.cmd = &cmd;
out.speaker_id = "saeko";
out.expression = cmd.args.size() >= 1 ? cmd.args.at(0) : "";
out.text = cmd.args.size() >= 2 ? cmd.args.at(1) : "";
return out;
}
if (speaker_ids_.find(tok) != speaker_ids_.end()) {
ScriptStep out;
out.kind = ScriptStep::Kind::Dialogue;
out.cmd = &cmd;
out.speaker_id = tok;
out.text = cmd.args.size() >= 1 ? cmd.args.at(0) : "";
if (tok != "m" && tok != "center" && tok != "radio") {
state.talked_to.insert(tok);
}
return out;
}
if (tok == "q" || tok == "allow") {
ScriptStep out;
out.kind = ScriptStep::Kind::Choice;
out.cmd = &cmd;
out.is_allow = (tok == "allow");
if (!cmd.args.empty()) {
out.options = split_pipe_values(cmd.args.at(0));
}
if (cmd.args.size() >= 2) {
out.expected = split_pipe_values(cmd.args.at(1));
}
return out;
}
if (tok == "wait") {
ScriptStep out;
out.kind = ScriptStep::Kind::Wait;
out.cmd = &cmd;
if (cmd.args.size() >= 2) {
out.expression = cmd.args.at(0);
out.wait_seconds = parse_float(cmd.args.at(1), 1.0f);
} else if (cmd.args.size() == 1) {
out.wait_seconds = parse_float(cmd.args.at(0), 1.0f);
}
return out;
}
if (tok == "goto") {
ScriptStep out;
out.kind = ScriptStep::Kind::GoTo;
out.cmd = &cmd;
out.goto_mode = cmd.args.size() >= 1 ? cmd.args.at(0) : "";
out.goto_name = cmd.args.size() >= 2 ? cmd.args.at(1) : "";
out.goto_variant = cmd.args.size() >= 3 ? cmd.args.at(2) : "";
return out;
}
ScriptStep out;
out.kind = ScriptStep::Kind::SceneCommand;
out.cmd = &cmd;
return out;
}
ScriptStep eof;
eof.kind = ScriptStep::Kind::EndOfScript;
return eof;
}
}  // namespace saeko




