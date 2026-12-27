#include "joystick.h"

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/joystick.h>
#include <unistd.h>

namespace kiosk {

int open_joystick_device(const std::string &path) { return open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); }

int find_joystick(const std::string &input_dir) {
    DIR *dir = opendir(input_dir.c_str());
    if (dir == nullptr) {
        return -1;
    }
    int fd = -1;
    const struct dirent *entry = nullptr;
    while (fd < 0 && (entry = readdir(dir)) != nullptr) {
        if (std::strncmp(entry->d_name, "js", 2) == 0) {
            fd = open_joystick_device(input_dir + "/" + entry->d_name);
        }
    }
    closedir(dir);
    return fd;
}

ReadResult read_events(int fd, AxisTracker &axes, const std::function<void(Action)> &perform) {
    struct js_event event{};
    ssize_t count = read(fd, &event, sizeof(event));
    while (count == static_cast<ssize_t>(sizeof(event))) {
        // The synthetic JS_EVENT_INIT events the driver sends on open (the
        // initial state, with that bit set in type) match neither branch.
        if (event.type == JS_EVENT_BUTTON) {
            if (event.value == 1) {
                perform(button_action(event.number));
            }
        } else if (event.type == JS_EVENT_AXIS) {
            perform(axes.update({event.number, event.value}));
        }
        count = read(fd, &event, sizeof(event));
    }
    if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
        return ReadResult::Drained;
    }
    return ReadResult::Disconnected;
}

} // namespace kiosk
