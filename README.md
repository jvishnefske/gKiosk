# gKiosk

A lightweight GTK3/WebKit2 kiosk browser for Linux that displays a fullscreen web page, ideal for digital signage, point-of-sale displays, and dedicated web terminals.

## Quick Start

```bash
# Build
make

# Run (displays example.com by default)
./cmake-build/gKiosk

# Run with custom URL
KIOSK_URL=https://your-site.com ./cmake-build/gKiosk
```

## Features

- Fullscreen WebKit2 browser window
- Configurable target URL via `KIOSK_URL` environment variable
- JavaScript enabled, Java disabled by default
- Developer tools support
- Minimal resource footprint
- Cookies kept in an SQLite database, so logins survive a restart
- Xbox-style gamepad navigation (Linux joystick API, first `/dev/input/js*` device)

## Dependencies

- GTK+ 3.0
- WebKit2GTK 4.1
- Boost (Asio and Context, for taskHelper)
- CMake 3.20+
- Ninja build system

## Building

```bash
make clean   # Remove build artifacts
make         # Configure and build
make test    # Unit tests (gamepad mapping, controller reading, cookie path)
make lint    # clang-format and clang-tidy checks
make coverage coverage-check  # Coverage build, unit tests and smoke_test.sh under xvfb-run
```

`make coverage` writes an lcov HTML report to `coverage-report/` and
`coverage-build/sonarqube.xml` (gcovr, SonarQube generic format), which CI
sends to SonarCloud. `smoke_test.sh` starts the real kiosk on a virtual
display, drives it with a fake controller and stops it with SIGTERM.

## Configuration

| Environment Variable | Default | Description |
|---------------------|---------|-------------|
| `KIOSK_URL` | `https://example.com/` | URL to display in kiosk mode |
| `KIOSK_JOYSTICK` | first `/dev/input/js*` | Controller device to read instead of scanning `/dev/input`: an absolute path of letters, digits and `/ . _ - : + @`, with no `.` or `..` component. Any other value opens no controller |
| `XDG_DATA_HOME` | `$HOME/.local/share` | Cookies are stored in `$XDG_DATA_HOME/gkiosk/cookies.sqlite`. With neither this nor `HOME` set, cookies are kept in memory only |

## Gamepad

| Control | Action |
|---------|--------|
| D-pad, left stick | Arrow keys (one key press per push) |
| A | Enter |
| B | Back |
| Select | Reload the `KIOSK_URL` page |

A controller can be plugged in or removed while the kiosk runs; it is picked up again within about a second.

SIGTERM (as sent by `systemctl stop`) and SIGINT end the kiosk cleanly.

## Packaging

- Debian/Ubuntu: `dpkg-buildpackage -b -us -uc` builds `gkiosk_1.0.0-1_amd64.deb` from `debian/`. The package installs `/usr/bin/gkiosk` and `gkiosk.service`, and creates a `kiosk` system user. The service is not enabled automatically: put `KIOSK_URL=...` in `/etc/gkiosk/environment`, then `systemctl enable --now gkiosk`. It expects an X server on `DISPLAY=:0`.
- NixOS: `nix build .#gkiosk` builds the browser, `nix build .#iso` a bootable image that runs it fullscreen under the Cage compositor.

CI builds both and, on pushes to `main`, publishes them as a GitHub release.

## License

See LICENSE file for details.
