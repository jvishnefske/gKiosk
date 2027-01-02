#ifndef GKIOSK_KIOSK_LOGIC_H
#define GKIOSK_KIOSK_LOGIC_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

/**
 * The parts of the kiosk that do not need GTK or WebKit: how gamepad
 * events map to navigation actions and where cookies are stored. Kept
 * apart from main.cc so they can be unit tested without a display.
 */
namespace kiosk {

/** What a gamepad event asks the browser to do. */
enum class Action : std::uint8_t { None, Left, Right, Up, Down, Activate, Back, Home };

/** Stick deflection (out of 32767) past which a stick counts as pushed. */
inline constexpr int stick_threshold = 16384;

/** Axes 0..7 are tracked: sticks, triggers and the d-pad of an Xbox pad. */
inline constexpr std::size_t axis_count = 8;

/** One axis reading, as in the kernel's js_event: axis number, then value. */
struct AxisEvent {
    std::uint8_t number;
    int value;
};

/** The environment variables the cookie location depends on; null is unset. */
struct DataEnvironment {
    const char *xdg_data_home = nullptr;
    const char *home = nullptr;
};

/** Action for a button press: A activates, B goes back, Select goes home. */
Action button_action(std::uint8_t number);

/**
 * Direction an axis value points in: -1, 0 or 1. Left stick axes (0, 1)
 * use stick_threshold as a dead zone, d-pad axes (6, 7) use the sign, and
 * every other axis reports 0.
 */
int axis_direction(AxisEvent event);

/**
 * Turns the stream of axis events into one action per push. A held stick
 * repeats its value on every poll; only a change of direction produces an
 * action, and returning to centre produces none.
 */
class AxisTracker {
  public:
    Action update(AxisEvent event);
    void reset();

  private:
    std::array<int, axis_count> m_previous{};
};

/**
 * Directory holding the cookie database: $XDG_DATA_HOME/gkiosk, else
 * $HOME/.local/share/gkiosk. A null or empty variable counts as unset.
 * With neither set there is no private place to keep cookies and the
 * result is empty: a fixed path under /tmp could be created first by any
 * other local user, who would then own the kiosk's session cookies.
 */
std::optional<std::string> cookie_dir(const DataEnvironment &env);

/**
 * Controller device path from KIOSK_JOYSTICK, copied one character at a time
 * from the characters a device path may hold (letters, digits and
 * / . _ - : + @, as in /dev/input/js0 or a /dev/input/by-id link). Empty
 * when the value is not an absolute path, holds any other character, or has
 * a . or .. path component: such a value names no controller.
 */
std::optional<std::string> joystick_path(const char *requested);

/** URL to show: KIOSK_URL when set, otherwise https://example.com/. */
std::string home_url(const char *kiosk_url);

} // namespace kiosk

#endif
