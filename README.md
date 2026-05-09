# hypr-season

A Hyprland plugin that paints windows with effects of the current season:
a colored border tint and a per-window particle field (snowflakes,
falling leaves, drifting petals, sun glints).

Tested against Hyprland **0.54.3** on Arch Linux. Plugins are not
ABI-stable across Hyprland versions; rebuild after every Hyprland
upgrade.

---

## Features

- **Auto season**: meteorological calendar (Mar-May spring, Jun-Aug
  summer, Sep-Nov autumn, Dec-Feb winter), hemisphere-aware.
- **Per-window border tint** in a season palette, drawn over Hyprland's
  own border via `IPassElement`.
- **Per-window particle field** with season-specific motion / colors
  / sizes:
  - spring: pastel petals drifting down with sway
  - summer: small gold sun glints floating up + sparkling
  - autumn: orange/red/brown leaves falling fast
  - winter: white snowflakes gently drifting
- **Manual override + cycling**: dispatchers to set, advance, or
  reset to auto. Great for testing.
- **`hyprctl season`** for current state (text + JSON).
- **NDJSON logging** to `~/.cache/hypr-season.log`.

---

## Build

Requirements (Arch package names):

```
hyprland meson ninja base-devel pango cairo
```

Build:

```sh
./scripts/build-linux.sh
```

Output: `build/libhypr-season.so`. The build script does **not**
deploy.

---

## Install / deploy

```sh
# rebuild + deploy to repo root (default):
./scripts/install.sh

# skip the rebuild, just deploy what is already in build/:
./scripts/install.sh --no-build

# alternate location (e.g. XDG plugin dir):
./scripts/install.sh --target=$HOME/.local/share/hyprland/plugins

# overwrite even when the .so is currently mapped (use sparingly):
./scripts/install.sh --force

# build + deploy + also write ~/.config/hypr/hypr-season.conf:
./scripts/install.sh --write-config

# only (re)write the config; skip build + deploy:
./scripts/install.sh --config-only

# overwrite an existing hypr-season.conf (a timestamped backup is kept):
./scripts/install.sh --config-only --force-config
```

Default target is the **repo root** (so the path stays stable for the
`plugin = ...` line in `hyprland.conf` and matches what the script
prints in its "Next steps" output).

`install.sh` implements the safe-deploy pattern described in
KNOWLEDGE.md P3: it scans `/proc/*/maps` and refuses to overwrite a
`.so` that is currently mapped into a running Hyprland process
(otherwise: SIGBUS / crash on next unload). The recommended swap
sequence is:

```sh
hyprctl plugin unload /home/YOU/Projects/hypr-season/libhypr-season.so
./scripts/install.sh
hyprctl plugin load   /home/YOU/Projects/hypr-season/libhypr-season.so
```

Uninstall:

```sh
./scripts/uninstall.sh
```

---

## Configure

The fastest path is `./scripts/install.sh --write-config` once. That:

1. writes `~/.config/hypr/hypr-season.conf` with the `plugin = ...`
   line + a default `plugin { season { ... } }` block, and
2. appends `source = ~/.config/hypr/hypr-season.conf` to your
   `~/.config/hypr/hyprland.conf` (idempotent — only added if absent).

If you'd rather wire it up by hand, add this to your `hyprland.conf`
(full example: `examples/hyprland.conf.snippet`):

```hyprlang
plugin = /home/YOU/Projects/hypr-season/libhypr-season.so

plugin {
    season {
        mode       = auto         # auto | spring | summer | autumn | winter
        hemisphere = north        # north | south

        enabled            = true
        enable_border_tint = true
        enable_particles   = true

        intensity        = 0.6
        particle_density = 0.5
        border_width     = 2
    }
}
```

All keys can be reloaded live - changes apply on `hyprctl reload`.

### Reserved (registered but not yet acted upon)

- `enable_global_tint`
- `affect_floating_only`
- `affect_active_only`

These keys are accepted to keep config files forward-compatible.

---

## Dispatchers (great for testing)

| Dispatcher          | Effect                                                       |
| ------------------- | ------------------------------------------------------------ |
| `season:set <name>` | Override season (`spring`/`summer`/`autumn`/`winter`/`auto`) |
| `season:auto`       | Drop override, recompute from date                           |
| `season:next`       | Advance: spring -> summer -> autumn -> winter -> spring      |
| `season:prev`       | Reverse cycle                                                |
| `season:cycle`      | Alias of `season:next`                                       |
| `season:toggle`     | Disable/enable all visual effects globally                   |

Suggested keybinds (also in the example snippet):

```hyprlang
bind = SUPER,       F12, exec, hyprctl dispatch season:next
bind = SUPER SHIFT, F12, exec, hyprctl dispatch season:prev
bind = SUPER ALT,   F12, exec, hyprctl dispatch season:auto
bind = SUPER CTRL,  F12, exec, hyprctl dispatch season:toggle
```

`season:next` is the "cycle through seasons" toggle - cycles through
all four in order, useful for previewing each look.

---

## hyprctl

```sh
hyprctl season         # human-readable status
hyprctl -j season      # JSON status (pipe to jq, etc.)
```

The JSON includes current season, source (auto vs. override), enabled
state, hemisphere, tracked window count, and the resolved palette.

---

## Logs

NDJSON, one event per line, in:

```
~/.cache/hypr-season.log
```

Tail it during development:

```sh
tail -f ~/.cache/hypr-season.log
```

Plugin stderr is also captured by Hyprland's main log.

---

## Project layout

```
hypr-season/
  src/
    main.cpp           PLUGIN_INIT / PLUGIN_EXIT, dispatcher trampolines
    Manager.{hpp,cpp}  state singleton, listeners, frame stepper
    Decoration.{hpp,cpp}   IHyprWindowDecoration subclass
    PassElement.{hpp,cpp}  IPassElement subclass (actual GL draws)
    Particles.{hpp,cpp}    per-window particle simulation
    Season.{hpp,cpp}       season detection + palettes
    Log.{hpp,cpp}          NDJSON logger
  scripts/
    build-linux.sh     meson + ninja wrapper
    install.sh         build + safe-deploy with live-mapping guard
    uninstall.sh       remove deployed .so
  examples/
    hyprland.conf.snippet
  meson.build
  KNOWLEDGE.md         deep notes on Hyprland plugin gotchas
  README.md            (this file)
```

---

## Known limitations / notes

- Multi-monitor mixed scaling not exhaustively tested. Single-scale
  setups are well-behaved.
- Particles run while at least one window is on screen and
  `enable_particles = true`. This means continuous redraws on the
  affected monitors. CPU/GPU cost is modest but non-zero. Set
  `particle_density = 0` (or `season:toggle`) to pause.
- The plugin schedules window-box damage in `render.pre`, never full
  monitor damage, to avoid the NVIDIA livelock noted in `KNOWLEDGE.md J1`.
- The hot-reload path (`hyprctl plugin unload <full path>`) follows
  the unload-safety order in `KNOWLEDGE.md O4`. If you do see a crash
  on unload, please file a bug with the relevant
  `~/.cache/hypr-season.log` lines.

---

## License

MIT
