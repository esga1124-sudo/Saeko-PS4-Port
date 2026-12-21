#pragma once

// input.hpp - Capa de entrada aislada para DualShock 4 (PS4) + teclado dev.
//
// Reglas (AGENTS.md 3.4):
//   - Mapeo por posicion fisica mediante SDL_GameController / SDL_Joystick (OpenOrbis).
//   - Flag confirm_circle para alternar la convencion occidental (Cruz=confirmar)
//     frente a la japonesa (Circulo=confirmar) sin recompilar.
//   - Aislado de day_mode/night_mode/main para soportar PS4 real y shadPS4.

#include <SDL2/SDL.h>

#include <cstddef>
#include <cstdint>

namespace saeko {

enum class InputAction : std::uint8_t {
    Confirm = 0,
    Cancel,
    Menu,       // Triangulo / Y
    ActionAlt,  // Cuadrado / X
    Up,
    Down,
    Left,
    Right,
    L1,
    R1,
    Start,
    Select,
    Count
};

class InputManager {
public:
    InputManager() = default;
    ~InputManager();

    InputManager(const InputManager&) = delete;
    InputManager& operator=(const InputManager&) = delete;

    // Abre el primer mando compatible ya conectado.
    void init();
    void shutdown();

    // Llamar al inicio de cada frame antes de procesar SDL_PollEvent.
    void begin_frame();
    void handle_event(const SDL_Event& evento);

    bool is_held(InputAction action) const;
    bool just_pressed(InputAction action) const;
    bool just_released(InputAction action) const;

    // Stick izquierdo normalizado [-1.0, 1.0] con zona muerta aplicada.
    float left_stick_x() const { return stick_x_; }
    float left_stick_y() const { return stick_y_; }

    // True si se solicito cerrar la aplicacion (SDL_QUIT o Escape en dev).
    bool quit_requested() const { return quit_requested_; }

    // Convencion de botones: false = Cruz (A) confirma; true = Circulo (B) confirma.
    void set_confirm_circle(bool enabled) { confirm_circle_ = enabled; }
    bool confirm_circle() const { return confirm_circle_; }

    bool has_controller() const { return pad_ != nullptr || joy_ != nullptr; }

private:
    static constexpr std::size_t kActionCount =
        static_cast<std::size_t>(InputAction::Count);

    void open_first_controller();
    void set_button_state(SDL_GameControllerButton btn, bool down);
    void set_joy_button_state(Uint8 button, bool down);
    void set_joy_hat_state(Uint8 hat_value);
    void set_key_state(SDL_Keycode key, bool down);
    void update_stick_directions();
    void set_action(InputAction action, bool down);

    SDL_GameController* pad_ = nullptr;
    SDL_Joystick* joy_ = nullptr;
    SDL_JoystickID pad_instance_id_ = -1;

    bool current_[kActionCount] = {};
    bool previous_[kActionCount] = {};
    bool dpad_dir_[4] = {};   // Up, Down, Left, Right desde D-Pad o teclado
    bool stick_dir_[4] = {};  // Up, Down, Left, Right desde stick izquierdo

    float stick_x_ = 0.0f;
    float stick_y_ = 0.0f;
    Sint16 raw_axis_x_ = 0;
    Sint16 raw_axis_y_ = 0;

    bool confirm_circle_ = false;
    bool quit_requested_ = false;
};

}  // namespace saeko


