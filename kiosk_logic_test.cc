#include "kiosk_logic.h"

#include <iostream>
#include <string>

// Plain self-checking executable (no test framework in this repo): every
// failed expectation is printed and main() returns non-zero, which fails
// `make test` and the CTest run.

namespace {

using enum kiosk::Action;

/** Counts failed expectations; each test reports into the one it is given. */
class Checker {
  public:
    void operator()(bool ok, const char *what) {
        if (!ok) {
            std::cerr << "FAIL: " << what << '\n';
            ++m_failures;
        }
    }
    int failures() const { return m_failures; }

  private:
    int m_failures = 0;
};

void test_buttons(Checker &expect) {
    expect(kiosk::button_action(0) == Activate, "A activates");
    expect(kiosk::button_action(1) == Back, "B goes back");
    expect(kiosk::button_action(6) == Home, "Select goes home");
    expect(kiosk::button_action(2) == None, "X is unmapped");
    expect(kiosk::button_action(7) == None, "Start is unmapped");
    expect(kiosk::button_action(255) == None, "out-of-range button is unmapped");
}

void test_axis_direction(Checker &expect) {
    expect(kiosk::axis_direction({0, 0}) == 0, "centred stick has no direction");
    expect(kiosk::axis_direction({0, kiosk::stick_threshold}) == 0, "stick at the threshold is still in the dead zone");
    expect(kiosk::axis_direction({0, -kiosk::stick_threshold}) == 0, "stick at minus threshold is in the dead zone");
    expect(kiosk::axis_direction({0, kiosk::stick_threshold + 1}) == 1, "stick past the threshold points positive");
    expect(kiosk::axis_direction({1, -kiosk::stick_threshold - 1}) == -1, "stick past minus threshold points negative");
    expect(kiosk::axis_direction({1, 32767}) == 1, "full deflection points positive");
    expect(kiosk::axis_direction({0, -32767}) == -1, "full negative deflection points negative");

    expect(kiosk::axis_direction({6, 1}) == 1, "d-pad has no dead zone (positive)");
    expect(kiosk::axis_direction({7, -1}) == -1, "d-pad has no dead zone (negative)");
    expect(kiosk::axis_direction({6, 0}) == 0, "released d-pad has no direction");

    expect(kiosk::axis_direction({2, 32767}) == 0, "left trigger is not a direction");
    expect(kiosk::axis_direction({3, -32767}) == 0, "right stick is not mapped");
    expect(kiosk::axis_direction({5, 32767}) == 0, "right trigger is not a direction");
    expect(kiosk::axis_direction({200, 32767}) == 0, "unknown axis is not a direction");
}

void test_tracker_maps_axes_to_arrows(Checker &expect) {
    kiosk::AxisTracker tracker;
    expect(tracker.update({0, -32767}) == Left, "left stick left");
    expect(tracker.update({0, 32767}) == Right, "left stick straight to right");
    expect(tracker.update({1, -32767}) == Up, "left stick up");
    expect(tracker.update({1, 32767}) == Down, "left stick down");
    expect(tracker.update({6, -32767}) == Left, "d-pad left");
    expect(tracker.update({6, 32767}) == Right, "d-pad right");
    expect(tracker.update({7, -32767}) == Up, "d-pad up");
    expect(tracker.update({7, 32767}) == Down, "d-pad down");
}

void test_tracker_fires_once_per_push(Checker &expect) {
    kiosk::AxisTracker tracker;
    expect(tracker.update({0, 20000}) == Right, "first event past the threshold fires");
    expect(tracker.update({0, 25000}) == None, "held stick does not repeat");
    expect(tracker.update({0, 32767}) == None, "held stick still does not repeat");
    expect(tracker.update({0, 100}) == None, "returning to centre fires nothing");
    expect(tracker.update({0, 20000}) == Right, "pushing again fires again");
}

void test_tracker_keeps_axes_independent(Checker &expect) {
    kiosk::AxisTracker tracker;
    expect(tracker.update({0, 32767}) == Right, "x axis fires");
    expect(tracker.update({1, 32767}) == Down, "y axis fires while x is held");
    expect(tracker.update({6, 32767}) == Right, "d-pad fires while the stick is held");
    expect(tracker.update({0, 32767}) == None, "x axis is still held");
}

void test_tracker_ignores_unmapped_axes(Checker &expect) {
    kiosk::AxisTracker tracker;
    expect(tracker.update({2, 32767}) == None, "trigger axis fires nothing");
    expect(tracker.update({4, -32767}) == None, "right stick fires nothing");
    expect(tracker.update({8, 32767}) == None, "axis just past the tracked range is ignored");
    expect(tracker.update({255, 32767}) == None, "far out-of-range axis is ignored");
}

void test_tracker_reset_forgets_held_directions(Checker &expect) {
    kiosk::AxisTracker tracker;
    expect(tracker.update({7, 32767}) == Down, "d-pad down fires");
    expect(tracker.update({7, 32767}) == None, "held d-pad does not repeat");
    tracker.reset();
    expect(tracker.update({7, 32767}) == Down, "after a reset the same direction fires again");
}

void test_cookie_dir(Checker &expect) {
    kiosk::DataEnvironment env;
    expect(!kiosk::cookie_dir(env).has_value(), "no directory when neither variable is set");

    env.xdg_data_home = "";
    env.home = "";
    expect(!kiosk::cookie_dir(env).has_value(), "empty variables count as unset");
    env.xdg_data_home = nullptr;

    env.home = "/home/kiosk";
    expect(kiosk::cookie_dir(env) == "/home/kiosk/.local/share/gkiosk", "HOME fallback");

    env.xdg_data_home = "/data";
    expect(kiosk::cookie_dir(env) == "/data/gkiosk", "XDG_DATA_HOME wins over HOME");

    env.home = nullptr;
    expect(kiosk::cookie_dir(env) == "/data/gkiosk", "XDG_DATA_HOME alone");

    env.xdg_data_home = "";
    env.home = "/home/kiosk";
    expect(kiosk::cookie_dir(env) == "/home/kiosk/.local/share/gkiosk", "empty XDG_DATA_HOME falls back to HOME");
}

void test_joystick_path(Checker &expect) {
    expect(kiosk::joystick_path("/dev/input/js0") == "/dev/input/js0", "a js device node is kept");
    expect(kiosk::joystick_path("/dev/input/by-id/usb-Pad_Co._X+1@2:3-joystick") ==
               "/dev/input/by-id/usb-Pad_Co._X+1@2:3-joystick",
           "every allowed character is kept");
    expect(kiosk::joystick_path("/dev/input/by-path/pci-0000.00-js0") == "/dev/input/by-path/pci-0000.00-js0",
           "a dot inside a name is kept");
    expect(!kiosk::joystick_path(nullptr).has_value(), "unset names no device");
    expect(!kiosk::joystick_path("").has_value(), "empty names no device");
    expect(!kiosk::joystick_path("dev/input/js0").has_value(), "a relative path names no device");
    expect(!kiosk::joystick_path("/dev/input/js 0").has_value(), "a space names no device");
    expect(!kiosk::joystick_path("/dev/input/js0\n").has_value(), "a control character names no device");
    expect(!kiosk::joystick_path("/dev/../etc/shadow").has_value(), "a .. component names no device");
    expect(!kiosk::joystick_path("/dev/input/..").has_value(), "a trailing .. component names no device");
    expect(!kiosk::joystick_path("/dev/./input/js0").has_value(), "a . component names no device");
    expect(kiosk::joystick_path("/dev/input/..js0") == "/dev/input/..js0", "dots inside a name are no component");
}

void test_home_url(Checker &expect) {
    expect(kiosk::home_url(nullptr) == "https://example.com/", "default URL when KIOSK_URL is unset");
    expect(kiosk::home_url("https://kiosk.test/app") == "https://kiosk.test/app", "KIOSK_URL is used verbatim");
}

} // namespace

int main() {
    Checker expect;
    test_buttons(expect);
    test_axis_direction(expect);
    test_tracker_maps_axes_to_arrows(expect);
    test_tracker_fires_once_per_push(expect);
    test_tracker_keeps_axes_independent(expect);
    test_tracker_ignores_unmapped_axes(expect);
    test_tracker_reset_forgets_held_directions(expect);
    test_cookie_dir(expect);
    test_joystick_path(expect);
    test_home_url(expect);

    if (expect.failures() != 0) {
        std::cerr << expect.failures() << " expectation(s) failed\n";
        return 1;
    }
    std::cout << "kiosk_logic_test: all expectations passed\n";
    return 0;
}
