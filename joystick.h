#ifndef GKIOSK_JOYSTICK_H
#define GKIOSK_JOYSTICK_H

#include <linux/joystick.h>
#include <string>
#include <sys/types.h>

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

/** read(2) of one js_event; returns the byte count or -1 as read does. */
ssize_t read_event(int fd, js_event &event);

/**
 * How a read loop that stopped on count ended: a queue that ran dry (EAGAIN,
 * or EINTR: the next poll retries) is Drained; end of file, a short read or
 * any other error means the controller is gone.
 */
ReadResult end_of_reads(ssize_t count);

/**
 * Reads every queued js_event from fd and passes the action each one asks
 * for (button presses and axis changes, through axes) to perform, a callable
 * taking an Action. The synthetic JS_EVENT_INIT events the driver sends on
 * open (with that bit set in type) are not acted on.
 */
template <typename Perform>
ReadResult read_events(int fd, AxisTracker &axes, Perform &&perform) {
    js_event event{};
    ssize_t count = read_event(fd, event);
    while (count == static_cast<ssize_t>(sizeof(event))) {
        if (event.type == JS_EVENT_BUTTON) {
            if (event.value == 1) {
                perform(button_action(event.number));
            }
        } else if (event.type == JS_EVENT_AXIS) {
            perform(axes.update({event.number, event.value}));
        }
        count = read_event(fd, event);
    }
    return end_of_reads(count);
}

} // namespace kiosk

#endif
