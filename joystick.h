#ifndef GKIOSK_JOYSTICK_H
#define GKIOSK_JOYSTICK_H

#include <functional>
#include <string>

#include "kiosk_logic.h"

/**
 * Reading the Linux joystick device (linux/joystick.h) without GTK, so that
 * the device handling can be unit tested with a pipe in place of a
 * controller. main.cc maps the resulting actions onto the web view.
 */
namespace kiosk {

/** Opens a controller device read-only and non-blocking; -1 on failure. */
int open_joystick_device(const std::string &path);

/** Opens the first js* entry in input_dir that opens; -1 when none does. */
int find_joystick(const std::string &input_dir);

/** Whether the controller is still there after its queued events are read. */
enum class ReadResult { Drained, Disconnected };

/**
 * Reads every queued js_event from fd and passes the action each one asks
 * for (button presses and axis changes, through axes) to perform. A queue
 * that runs dry (EAGAIN, or EINTR: the next poll retries) is Drained;
 * end of file, a short read or any other error means the controller is gone.
 */
ReadResult read_events(int fd, AxisTracker &axes, const std::function<void(Action)> &perform);

} // namespace kiosk

#endif
