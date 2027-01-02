#include "joystick.h"

#include <array>
#include <cstddef>
#include <filesystem>
#include <span>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <linux/joystick.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// Plain self-checking executable, like kiosk_logic_test.cc: a pipe stands in
// for the controller, so the device handling runs without hardware.

namespace {

using enum kiosk::Action;
using kiosk::ReadResult;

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

/** The parts of a js_event the code under test looks at. */
struct Event {
    std::uint8_t type;
    std::uint8_t number;
    std::int16_t value;
};

/** A non-blocking pipe: read end as a controller would be opened. */
class Pipe {
  public:
    Pipe() {
        if (pipe2(m_fds.data(), O_NONBLOCK | O_CLOEXEC) != 0) {
            std::perror("pipe2");
            std::exit(2);
        }
    }
    Pipe(const Pipe &) = delete;
    Pipe &operator=(const Pipe &) = delete;
    ~Pipe() {
        close_writer();
        close(m_fds[0]);
    }
    int reader() const { return m_fds[0]; }
    void write_event(const Event &wanted) const {
        js_event event{};
        event.type = wanted.type;
        event.number = wanted.number;
        event.value = wanted.value;
        write_bytes(std::as_bytes(std::span(&event, 1)));
    }
    void write_bytes(std::span<const std::byte> bytes) const {
        if (write(m_fds[1], bytes.data(), bytes.size()) != static_cast<ssize_t>(bytes.size())) {
            std::perror("write");
            std::exit(2);
        }
    }
    void close_writer() {
        if (m_fds[1] >= 0) {
            close(m_fds[1]);
            m_fds[1] = -1;
        }
    }

  private:
    std::array<int, 2> m_fds{-1, -1};
};

std::vector<kiosk::Action> drain(int fd, kiosk::AxisTracker &axes, ReadResult &result) {
    std::vector<kiosk::Action> actions;
    result = kiosk::read_events(fd, axes, [&actions](kiosk::Action action) { actions.push_back(action); });
    return actions;
}

void test_buttons_and_axes(Checker &expect) {
    Pipe pipe;
    kiosk::AxisTracker axes;
    pipe.write_event({JS_EVENT_BUTTON, 0, 1});                 // A pressed
    pipe.write_event({JS_EVENT_BUTTON, 0, 0});                 // A released: no action
    pipe.write_event({JS_EVENT_AXIS, 0, 32767});               // stick right
    pipe.write_event({JS_EVENT_AXIS, 0, 32000});               // still right: no action
    pipe.write_event({JS_EVENT_AXIS, 7, -1});                  // d-pad up
    pipe.write_event({JS_EVENT_BUTTON, 6, 1});                 // Select
    pipe.write_event({JS_EVENT_BUTTON | JS_EVENT_INIT, 1, 1}); // initial state: ignored
    ReadResult result{};
    const auto actions = drain(pipe.reader(), axes, result);
    expect(result == ReadResult::Drained, "an emptied queue counts as drained");
    const std::vector wanted{Activate, Right, None, Up, Home};
    expect(actions == wanted, "presses and axis changes become actions in order");

    // The tracker keeps its state between reads: the held stick is no news.
    pipe.write_event({JS_EVENT_AXIS, 0, 32767});
    pipe.write_event({JS_EVENT_AXIS, 0, 0});
    const auto later = drain(pipe.reader(), axes, result);
    expect(later == std::vector{None, None}, "held then centred stick asks for nothing");
    expect(result == ReadResult::Drained, "second read drains too");
}

void test_disconnect(Checker &expect) {
    Pipe pipe;
    kiosk::AxisTracker axes;
    pipe.write_event({JS_EVENT_BUTTON, 1, 1});
    pipe.close_writer();
    ReadResult result{};
    const auto actions = drain(pipe.reader(), axes, result);
    expect(actions == std::vector{Back}, "queued events are read before end of file");
    expect(result == ReadResult::Disconnected, "end of file means the controller is gone");
}

void test_short_read(Checker &expect) {
    Pipe pipe;
    kiosk::AxisTracker axes;
    const std::array partial{std::byte{1}, std::byte{2}, std::byte{3}};
    pipe.write_bytes(partial);
    ReadResult result{};
    const auto actions = drain(pipe.reader(), axes, result);
    expect(actions.empty(), "a partial event is not acted on");
    expect(result == ReadResult::Disconnected, "a short read means the controller is gone");
}

void test_bad_descriptor(Checker &expect) {
    kiosk::AxisTracker axes;
    ReadResult result{};
    const auto actions = drain(-1, axes, result);
    expect(actions.empty() && result == ReadResult::Disconnected, "a read error other than EAGAIN disconnects");
}

/**
 * A private scratch directory, removed with everything in it at the end. It
 * is made in the working directory (the build tree the tests run from), not
 * in a shared, world-writable one such as /tmp, so no other user can place
 * or swap files in it.
 */
class TempDir {
  public:
    TempDir() {
        // mkdtemp creates the directory with mode 0700 and a unique name.
        std::string pattern = "gkiosk-test-XXXXXX";
        if (mkdtemp(pattern.data()) == nullptr) {
            std::perror("mkdtemp");
            std::exit(2);
        }
        m_path = std::filesystem::absolute(pattern).string();
    }
    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
    ~TempDir() {
        for (const auto &file : m_files) {
            unlink(file.c_str());
        }
        rmdir(m_path.c_str());
    }
    const std::string &path() const { return m_path; }
    std::string add(const std::string &name, mode_t mode) {
        const std::string file = m_path + "/" + name;
        const int fd = open(file.c_str(), O_CREAT | O_WRONLY | O_CLOEXEC, mode);
        if (fd < 0) {
            std::perror("open");
            std::exit(2);
        }
        close(fd);
        // Set the mode explicitly: the umask must not decide the test.
        chmod(file.c_str(), mode);
        m_files.push_back(file);
        return file;
    }

  private:
    std::string m_path;
    std::vector<std::string> m_files;
};

bool opens(int fd) {
    if (fd < 0) {
        return false;
    }
    const int flags = fcntl(fd, F_GETFL);
    close(fd);
    return (flags & O_NONBLOCK) != 0;
}

void test_open(Checker &expect) {
    TempDir dir;
    expect(kiosk::find_joystick(dir.path()) == -1, "an empty input directory has no controller");
    dir.add("event0", 0644);
    expect(kiosk::find_joystick(dir.path()) == -1, "only js* devices count as controllers");
    expect(kiosk::find_joystick(dir.path() + "/missing") == -1, "a missing input directory has no controller");

    const std::string device = dir.add("js0", 0644);
    expect(opens(kiosk::find_joystick(dir.path())), "the js* device is opened non-blocking");
    expect(opens(kiosk::open_joystick_device(device)), "an explicit device path is opened non-blocking");
    expect(kiosk::open_joystick_device(dir.path() + "/js9") == -1, "a missing device does not open");
}

void test_unreadable_device_skipped(Checker &expect) {
    if (geteuid() == 0) {
        return; // root opens files whatever their mode
    }
    TempDir dir;
    dir.add("js0", 0000);
    expect(kiosk::find_joystick(dir.path()) == -1, "a device that cannot be opened is skipped");
}

} // namespace

int main() {
    Checker expect;
    test_buttons_and_axes(expect);
    test_disconnect(expect);
    test_short_read(expect);
    test_bad_descriptor(expect);
    test_open(expect);
    test_unreadable_device_skipped(expect);
    if (expect.failures() != 0) {
        std::cerr << expect.failures() << " expectation(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "all joystick tests passed\n";
    return EXIT_SUCCESS;
}
