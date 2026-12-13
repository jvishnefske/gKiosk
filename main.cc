#include <memory>
#include <webkit2/webkit2.h>
#include <gtk/gtk.h>
#include <cstdlib>
#include <optional>
#include <string>
#include <algorithm>
#include <linux/joystick.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <cstring>
#include <cerrno>
#include "kiosk_logic.h"

// The joystick is polled from the GTK main loop every poll_interval_ms.
// While no controller is open, /dev/input is rescanned only every
// rescan_ticks polls (about once a second) instead of on every poll.
static const guint poll_interval_ms = 16;
static const int rescan_ticks = 60;

// Everything the callbacks share. main() owns the one instance and hands it
// to GTK as the callbacks' user data, so no mutable state is global.
struct Kiosk {
    WebKitWebView *web_view = nullptr;
    int js_fd = -1;
    int rescan_countdown = 0;
    kiosk::AxisTracker axes;
};

static void setup_persistent_cookies(WebKitWebContext *context) {
    WebKitCookieManager *cookie_manager = webkit_web_context_get_cookie_manager(context);
    webkit_cookie_manager_set_accept_policy(cookie_manager, WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY);
    kiosk::DataEnvironment env;
    env.xdg_data_home = std::getenv("XDG_DATA_HOME");
    env.home = std::getenv("HOME");
    const std::optional<std::string> cookie_dir = kiosk::cookie_dir(env);
    if (!cookie_dir) {
        g_warning("neither XDG_DATA_HOME nor HOME is set; cookies will not persist");
        return;
    }
    if (g_mkdir_with_parents(cookie_dir->c_str(), 0700) != 0) {
        g_warning("cannot create %s: %s; cookies will not persist", cookie_dir->c_str(), g_strerror(errno));
        return;
    }
    const std::string cookie_file = *cookie_dir + "/cookies.sqlite";
    webkit_cookie_manager_set_persistent_storage(cookie_manager, cookie_file.c_str(),
                                                 WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
}

static int open_joystick() {
    DIR *dir = opendir("/dev/input");
    if (dir == nullptr) {
        return -1;
    }
    const struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        if (std::strncmp(entry->d_name, "js", 2) == 0) {
            std::string path = std::string("/dev/input/") + entry->d_name;
            int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd >= 0) {
                closedir(dir);
                return fd;
            }
        }
    }
    closedir(dir);
    return -1;
}

static void inject_key_event(WebKitWebView *web_view, guint keyval) {
    auto *widget = GTK_WIDGET(web_view);
    GdkWindow *gdk_window = gtk_widget_get_window(widget);
    if (gdk_window == nullptr) {
        return;
    }
    GdkEvent *press = gdk_event_new(GDK_KEY_PRESS);
    press->key.window = static_cast<GdkWindow *>(g_object_ref(gdk_window));
    press->key.keyval = keyval;
    press->key.send_event = TRUE;
    press->key.time = GDK_CURRENT_TIME;
    gtk_main_do_event(press);

    GdkEvent *release = gdk_event_new(GDK_KEY_RELEASE);
    release->key.window = static_cast<GdkWindow *>(g_object_ref(gdk_window));
    release->key.keyval = keyval;
    release->key.send_event = TRUE;
    release->key.time = GDK_CURRENT_TIME;
    gtk_main_do_event(release);

    gdk_event_free(press);
    gdk_event_free(release);
}

static void perform(WebKitWebView *web_view, kiosk::Action action) {
    using enum kiosk::Action;
    switch (action) {
    case Left:
        inject_key_event(web_view, GDK_KEY_Left);
        break;
    case Right:
        inject_key_event(web_view, GDK_KEY_Right);
        break;
    case Up:
        inject_key_event(web_view, GDK_KEY_Up);
        break;
    case Down:
        inject_key_event(web_view, GDK_KEY_Down);
        break;
    case Activate:
        inject_key_event(web_view, GDK_KEY_Return);
        break;
    case Back:
        webkit_web_view_go_back(web_view);
        break;
    case Home:
        webkit_web_view_load_uri(web_view, kiosk::home_url(std::getenv("KIOSK_URL")).c_str());
        break;
    case None:
        break;
    }
}

static gboolean poll_joystick(gpointer user_data) {
    auto *state = static_cast<Kiosk *>(user_data);
    if (state->js_fd < 0) {
        if (state->rescan_countdown > 0) {
            --state->rescan_countdown;
            return TRUE;
        }
        state->rescan_countdown = rescan_ticks;
        state->js_fd = open_joystick();
        return TRUE;
    }
    struct js_event event {};
    ssize_t count = read(state->js_fd, &event, sizeof(event));
    while (count == static_cast<ssize_t>(sizeof(event))) {
        if (event.type == JS_EVENT_BUTTON) {
            if (event.value == 1) {
                perform(state->web_view, kiosk::button_action(event.number));
            }
        } else if (event.type == JS_EVENT_AXIS) {
            perform(state->web_view, state->axes.update({event.number, event.value}));
        }
        count = read(state->js_fd, &event, sizeof(event));
    }
    // A drained queue fails with EAGAIN (or EINTR; the next poll retries).
    // Any other outcome, including end of file and a short read, which do
    // not set errno, means the controller is gone: close it so that a
    // later poll can find it again once it is plugged back in.
    if (const bool drained = count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR); !drained) {
        close(state->js_fd);
        state->js_fd = -1;
        state->axes.reset();
    }
    return TRUE;
}

extern "C" {
void activate(GtkApplication *app, gpointer user_data) {
    auto *state = static_cast<Kiosk *>(user_data);
    const std::string url = kiosk::home_url(std::getenv("KIOSK_URL"));

    WebKitWebContext *context = webkit_web_context_get_default();
    setup_persistent_cookies(context);

    WebKitWebView *web_view = WEBKIT_WEB_VIEW(webkit_web_view_new_with_context(context));
    state->web_view = web_view;
    WebKitSettings *settings = webkit_settings_new();
    webkit_settings_set_enable_javascript(settings, gtk_true());
    webkit_settings_set_enable_caret_browsing(settings, gtk_false());
    webkit_settings_set_enable_developer_extras(settings, gtk_true());
    webkit_settings_set_enable_fullscreen(settings, gtk_true());
    webkit_web_view_set_settings(web_view, settings);
    webkit_web_view_load_uri(web_view, url.c_str());
    GtkWindow *window{GTK_WINDOW(gtk_application_window_new(app))};
    g_object_unref(settings);
    gtk_window_fullscreen(GTK_WINDOW(window));
    gtk_container_add(GTK_CONTAINER(window), GTK_WIDGET(web_view));
    gtk_widget_show_all(GTK_WIDGET(window));

    state->js_fd = open_joystick();
    g_timeout_add(poll_interval_ms, poll_joystick, state);
}
}

int main(int argc, char **argv) {
    Kiosk state;
    std::shared_ptr<GtkApplication> p_app{gtk_application_new(nullptr, G_APPLICATION_DEFAULT_FLAGS), g_object_unref};
    g_signal_connect(p_app.get(), "activate", G_CALLBACK(activate), &state);
    const auto status = g_application_run(G_APPLICATION(p_app.get()), argc, argv);
    if (state.js_fd >= 0) {
        close(state.js_fd);
    }
    return status;
}
