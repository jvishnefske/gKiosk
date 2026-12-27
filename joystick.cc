#include "joystick.h"

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

namespace kiosk {

int open_joystick_device(const std::string &path) { return open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); }

int find_joystick(const std::string &input_dir) {
    DIR *dir = opendir(input_dir.c_str());
    if (dir == nullptr) {
        return -1;
    }
    int fd = -1;
    for (const struct dirent *entry = readdir(dir); entry != nullptr; entry = readdir(dir)) {
        if (std::strncmp(entry->d_name, "js", 2) == 0) {
            fd = open_joystick_device(input_dir + "/" + entry->d_name);
            if (fd >= 0) {
                break;
            }
        }
    }
    closedir(dir);
    return fd;
}

ssize_t read_event(int fd, js_event &event) { return read(fd, &event, sizeof(event)); }

ReadResult end_of_reads(ssize_t count) {
    if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
        return ReadResult::Drained;
    }
    return ReadResult::Disconnected;
}

} // namespace kiosk
