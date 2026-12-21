#include "input.hpp"

#include <cstdio>
#include <cstring>

namespace saeko {

namespace {

constexpr Sint16 kStickDeadzone = 8000;
constexpr float kStickMax = 32767.0f;

float normalize_axis(Sint16 raw) {
    if (raw > -kStickDeadzone && raw < kStickDeadzone) {
        return 0.0f;
    }
    const float val = static_cast<float>(raw) / kStickMax;
    if (val < -1.0f) {
        return -1.0f;
    }
    if (val > 1.0f) {
        return 1.0f;
    }
    return val;
}

}  // namespace

InputManager::~InputManager() {
    shutdown();
}

void InputManager::init() {
    std::memset(current_, 0, sizeof(current_));
    std::memset(previous_, 0, sizeof(previous_));
    std::memset(dpad_dir_, 0, sizeof(dpad_dir_));
    std::memset(stick_dir_, 0, sizeof(stick_dir_));
    open_first_controller();
}

void InputManager::shutdown() {
    if (pad_) {
        SDL_GameControllerClose(pad_);
        pad_ = nullptr;
    }
    if (joy_) {
        SDL_JoystickClose(joy_);
        joy_ = nullptr;
    }
    pad_instance_id_ = -1;
}

void InputManager::open_first_controller() {
    if (pad_ || joy_) {
        return;
    }
    const int joysticks = SDL_NumJoysticks();
    for (int i = 0; i < joysticks; ++i) {
        if (SDL_IsGameController(i)) {
            if (SDL_GameController* opened = SDL_GameControllerOpen(i)) {
                pad_ = opened;
                SDL_Joystick* joy = SDL_GameControllerGetJoystick(pad_);
                pad_instance_id_ = joy ? SDL_JoystickInstanceID(joy) : -1;
                const char* name = SDL_GameControllerName(pad_);
                std::printf("[SAEKO][Input] GameController %d: %s\n",
                            i, name ? name : "DualShock 4");
                return;
            }
        }
    }

    for (int i = 0; i < joysticks; ++i) {
        if (SDL_Joystick* opened = SDL_JoystickOpen(i)) {
            joy_ = opened;
            pad_instance_id_ = SDL_JoystickInstanceID(joy_);
            const char* name = SDL_JoystickName(joy_);
            std::printf("[SAEKO][Input] Joystick PS4 %d: %s (botones=%d, ejes=%d, hats=%d)\n",
                        i,
                        name ? name : "PS4 Controller",
                        SDL_JoystickNumButtons(joy_),
                        SDL_JoystickNumAxes(joy_),
                        SDL_JoystickNumHats(joy_));
            return;
        }
    }

    std::printf("[SAEKO][Input] Sin mando compatible; modo teclado.\n");
}

void InputManager::begin_frame() {
    std::memcpy(previous_, current_, sizeof(current_));
    quit_requested_ = false;
}

void InputManager::handle_event(const SDL_Event& evento) {
    switch (evento.type) {
        case SDL_QUIT:
            quit_requested_ = true;
            break;

        case SDL_CONTROLLERDEVICEADDED:
        case SDL_JOYDEVICEADDED:
            if (!has_controller()) {
                open_first_controller();
            }
            break;

        case SDL_CONTROLLERDEVICEREMOVED:
            if (pad_ && evento.cdevice.which == pad_instance_id_) {
                std::printf("[SAEKO][Input] Mando desconectado.\n");
                shutdown();
                open_first_controller();
            }
            break;

        case SDL_JOYDEVICEREMOVED:
            if (joy_ && evento.jdevice.which == pad_instance_id_) {
                std::printf("[SAEKO][Input] Joystick PS4 desconectado.\n");
                shutdown();
                open_first_controller();
            }
            break;

        case SDL_CONTROLLERBUTTONDOWN:
            set_button_state(
                static_cast<SDL_GameControllerButton>(evento.cbutton.button), true);
            break;

        case SDL_CONTROLLERBUTTONUP:
            set_button_state(
                static_cast<SDL_GameControllerButton>(evento.cbutton.button), false);
            break;

        case SDL_CONTROLLERAXISMOTION:
            if (evento.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                raw_axis_x_ = evento.caxis.value;
                stick_x_ = normalize_axis(raw_axis_x_);
                update_stick_directions();
            } else if (evento.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                raw_axis_y_ = evento.caxis.value;
                stick_y_ = normalize_axis(raw_axis_y_);
                update_stick_directions();
            }
            break;

        case SDL_JOYBUTTONDOWN:
            if (joy_ && evento.jbutton.which == pad_instance_id_) {
                set_joy_button_state(evento.jbutton.button, true);
            }
            break;

        case SDL_JOYBUTTONUP:
            if (joy_ && evento.jbutton.which == pad_instance_id_) {
                set_joy_button_state(evento.jbutton.button, false);
            }
            break;

        case SDL_JOYHATMOTION:
            if (joy_ && evento.jhat.which == pad_instance_id_ && evento.jhat.hat == 0) {
                set_joy_hat_state(evento.jhat.value);
            }
            break;

        case SDL_JOYAXISMOTION:
            if (joy_ && evento.jaxis.which == pad_instance_id_) {
                if (evento.jaxis.axis == 0) {
                    raw_axis_x_ = evento.jaxis.value;
                    stick_x_ = normalize_axis(raw_axis_x_);
                    update_stick_directions();
                } else if (evento.jaxis.axis == 1) {
                    raw_axis_y_ = evento.jaxis.value;
                    stick_y_ = normalize_axis(raw_axis_y_);
                    update_stick_directions();
                }
            }
            break;

        case SDL_KEYDOWN:
            if (evento.key.repeat == 0) {
                if (evento.key.keysym.sym == SDLK_ESCAPE) {
                    quit_requested_ = true;
                }
                set_key_state(evento.key.keysym.sym, true);
            }
            break;

        case SDL_KEYUP:
            set_key_state(evento.key.keysym.sym, false);
            break;

        default:
            break;
    }
}

void InputManager::set_action(InputAction action, bool down) {
    current_[static_cast<std::size_t>(action)] = down;
}

void InputManager::set_button_state(SDL_GameControllerButton btn, bool down) {
    switch (btn) {
        case SDL_CONTROLLER_BUTTON_A:
            set_action(confirm_circle_ ? InputAction::Cancel : InputAction::Confirm, down);
            break;
        case SDL_CONTROLLER_BUTTON_B:
            set_action(confirm_circle_ ? InputAction::Confirm : InputAction::Cancel, down);
            break;
        case SDL_CONTROLLER_BUTTON_X:
            set_action(InputAction::ActionAlt, down);
            break;
        case SDL_CONTROLLER_BUTTON_Y:
            set_action(InputAction::Menu, down);
            break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
            set_action(InputAction::L1, down);
            break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            set_action(InputAction::R1, down);
            break;
        case SDL_CONTROLLER_BUTTON_START:
            set_action(InputAction::Start, down);
            break;
        case SDL_CONTROLLER_BUTTON_BACK:
            set_action(InputAction::Select, down);
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
            dpad_dir_[0] = down;
            set_action(InputAction::Up, dpad_dir_[0] || stick_dir_[0]);
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
            dpad_dir_[1] = down;
            set_action(InputAction::Down, dpad_dir_[1] || stick_dir_[1]);
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
            dpad_dir_[2] = down;
            set_action(InputAction::Left, dpad_dir_[2] || stick_dir_[2]);
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
            dpad_dir_[3] = down;
            set_action(InputAction::Right, dpad_dir_[3] || stick_dir_[3]);
            break;
        default:
            break;
    }
}

void InputManager::set_joy_button_state(Uint8 button, bool down) {
    switch (button) {
        case 0:
            set_action(confirm_circle_ ? InputAction::Cancel : InputAction::Confirm, down);
            break;
        case 1:
            set_action(confirm_circle_ ? InputAction::Confirm : InputAction::Cancel, down);
            break;
        case 2:
            set_action(InputAction::ActionAlt, down);
            break;
        case 3:
            set_action(InputAction::Menu, down);
            break;
        case 4:
            set_action(InputAction::L1, down);
            break;
        case 5:
            set_action(InputAction::R1, down);
            break;
        case 8:
            set_action(InputAction::Select, down);
            break;
        case 9:
            set_action(InputAction::Start, down);
            break;
        case 12:
            dpad_dir_[0] = down;
            set_action(InputAction::Up, dpad_dir_[0] || stick_dir_[0]);
            break;
        case 13:
            dpad_dir_[1] = down;
            set_action(InputAction::Down, dpad_dir_[1] || stick_dir_[1]);
            break;
        case 14:
            dpad_dir_[2] = down;
            set_action(InputAction::Left, dpad_dir_[2] || stick_dir_[2]);
            break;
        case 15:
            dpad_dir_[3] = down;
            set_action(InputAction::Right, dpad_dir_[3] || stick_dir_[3]);
            break;
        default:
            break;
    }
}

void InputManager::set_joy_hat_state(Uint8 hat_value) {
    dpad_dir_[0] = (hat_value & SDL_HAT_UP) != 0;
    dpad_dir_[1] = (hat_value & SDL_HAT_DOWN) != 0;
    dpad_dir_[2] = (hat_value & SDL_HAT_LEFT) != 0;
    dpad_dir_[3] = (hat_value & SDL_HAT_RIGHT) != 0;

    set_action(InputAction::Up, dpad_dir_[0] || stick_dir_[0]);
    set_action(InputAction::Down, dpad_dir_[1] || stick_dir_[1]);
    set_action(InputAction::Left, dpad_dir_[2] || stick_dir_[2]);
    set_action(InputAction::Right, dpad_dir_[3] || stick_dir_[3]);
}

void InputManager::set_key_state(SDL_Keycode key, bool down) {
    switch (key) {
        case SDLK_RETURN:
case SDLK_SPACE:
case SDLK_z:
set_action(InputAction::Confirm, down);
break;
case SDLK_BACKSPACE:
case SDLK_x:
case SDLK_ESCAPE:
set_action(InputAction::Cancel, down);
break;
case SDLK_c:
set_action(InputAction::ActionAlt, down);
break;
case SDLK_m:
set_action(InputAction::Menu, down);
break;
case SDLK_q:
set_action(InputAction::L1, down);
break;
case SDLK_e:
set_action(InputAction::R1, down);
break;
case SDLK_TAB:
set_action(InputAction::Start, down);
break;
case SDLK_F1:
set_action(InputAction::Select, down);
break;
case SDLK_UP:
case SDLK_w:
dpad_dir_[0] = down;
set_action(InputAction::Up, dpad_dir_[0] || stick_dir_[0]);
break;
case SDLK_DOWN:
case SDLK_s:
dpad_dir_[1] = down;
set_action(InputAction::Down, dpad_dir_[1] || stick_dir_[1]);
break;
case SDLK_LEFT:
case SDLK_a:
dpad_dir_[2] = down;
set_action(InputAction::Left, dpad_dir_[2] || stick_dir_[2]);
break;
case SDLK_RIGHT:
case SDLK_d:
dpad_dir_[3] = down;
set_action(InputAction::Right, dpad_dir_[3] || stick_dir_[3]);
break;
default:
break;
}
}
void InputManager::update_stick_directions() {
stick_dir_[0] = (raw_axis_y_ < -kStickDeadzone);
stick_dir_[1] = (raw_axis_y_ > kStickDeadzone);
stick_dir_[2] = (raw_axis_x_ < -kStickDeadzone);
stick_dir_[3] = (raw_axis_x_ > kStickDeadzone);
set_action(InputAction::Up, dpad_dir_[0] || stick_dir_[0]);
set_action(InputAction::Down, dpad_dir_[1] || stick_dir_[1]);
set_action(InputAction::Left, dpad_dir_[2] || stick_dir_[2]);
set_action(InputAction::Right, dpad_dir_[3] || stick_dir_[3]);
}
bool InputManager::is_held(InputAction action) const {
return current_[static_cast<std::size_t>(action)];
}
bool InputManager::just_pressed(InputAction action) const {
const std::size_t idx = static_cast<std::size_t>(action);
return current_[idx] && !previous_[idx];
}
bool InputManager::just_released(InputAction action) const {
const std::size_t idx = static_cast<std::size_t>(action);
return !current_[idx] && previous_[idx];
}
}  // namespace saeko


