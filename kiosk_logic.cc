#include "kiosk_logic.h"

namespace kiosk {

namespace {

constexpr std::uint8_t button_a = 0;
constexpr std::uint8_t button_b = 1;
constexpr std::uint8_t button_select = 6;

constexpr std::uint8_t axis_left_stick_x = 0;
constexpr std::uint8_t axis_left_stick_y = 1;
constexpr std::uint8_t axis_dpad_x = 6;
constexpr std::uint8_t axis_dpad_y = 7;

int sign_beyond(int value, int threshold) {
    if (value < -threshold) {
        return -1;
    }
    if (value > threshold) {
        return 1;
    }
    return 0;
}

bool is_horizontal(std::uint8_t number) { return number == axis_left_stick_x || number == axis_dpad_x; }

bool is_set(const char *variable) { return variable != nullptr && *variable != '\0'; }

} // namespace

Action button_action(std::uint8_t number) {
    switch (number) {
    case button_a:
        return Action::Activate;
    case button_b:
        return Action::Back;
    case button_select:
        return Action::Home;
    default:
        return Action::None;
    }
}

int axis_direction(AxisEvent event) {
    switch (event.number) {
    case axis_left_stick_x:
    case axis_left_stick_y:
        return sign_beyond(event.value, stick_threshold);
    case axis_dpad_x:
    case axis_dpad_y:
        return sign_beyond(event.value, 0);
    default:
        return 0;
    }
}

Action AxisTracker::update(AxisEvent event) {
    if (event.number >= m_previous.size()) {
        return Action::None;
    }
    const int direction = axis_direction(event);
    if (direction == m_previous.at(event.number)) {
        return Action::None;
    }
    m_previous.at(event.number) = direction;
    if (direction == 0) {
        return Action::None;
    }
    if (is_horizontal(event.number)) {
        return direction < 0 ? Action::Left : Action::Right;
    }
    return direction < 0 ? Action::Up : Action::Down;
}

void AxisTracker::reset() { m_previous.fill(0); }

std::optional<std::string> cookie_dir(const DataEnvironment &env) {
    if (is_set(env.xdg_data_home)) {
        return std::string(env.xdg_data_home) + "/gkiosk";
    }
    if (is_set(env.home)) {
        return std::string(env.home) + "/.local/share/gkiosk";
    }
    return std::nullopt;
}

std::string home_url(const char *kiosk_url) {
    if (kiosk_url == nullptr) {
        return "https://example.com/";
    }
    return kiosk_url;
}

} // namespace kiosk
