# KNOWLEDGE.md - Hyprland plugin development notes

Reference notes accumulated while building two prior plugins:
- `hello1` (overlay text via render-stage hook).
- `hypr-tagger` (per-window tag decorations via IHyprWindowDecoration +
  IPassElement). This one taught the hard lessons about Hyprland 0.54's
  CRenderPass machinery and the dlopen/unload danger zone.

Use this as the starting baseline for any new Hyprland plugin in this
workspace. Section IDs are stable; reference them in code comments
(`see KNOWLEDGE.md S2`).

---

## A - Toolchain & system requirements

- **A1** Hyprland plugins are C++ shared objects (`.so`) the compositor
  loads via `dlopen()`. They are **not** layer-shell clients - they live
  inside the compositor process, sharing its address space and crashes.
- **A2** ABI is **not** stable. A plugin must be built against the exact
  Hyprland version running on the target machine. The loader rejects
  mismatches via `__hyprland_api_get_client_hash`.
- **A3** Required packages on Arch: `hyprland meson ninja base-devel
  pango cairo`. `pkg-config --modversion hyprland` is the source of
  truth; the build script should read it and bail on missing.
- **A4** Use the same compiler family/major version Hyprland was built
  with (Arch's package was built with system gcc; gcc 16.x as of
  2026-05).
- **A5** C++ standard: Hyprland headers assume **C++26**. Set
  `cpp_std=c++26` in meson. Lower standards may compile but hit issues
  with newer header constructs (e.g. `string_view::contains`,
  `string::starts_with`).

## B - Project skeleton

```
<plugin>/
  src/
    main.cpp              # PLUGIN_INIT / PLUGIN_EXIT, dispatchers, hyprctl
    Log.{cpp,hpp}         # NDJSON logger to stderr + ~/.cache/<plugin>.log
    <Feature>.{cpp,hpp}   # one TU per logical unit
  scripts/
    build-linux.sh        # idempotent meson+ninja wrapper
    install.sh            # safe deploy with is-loaded guard
    uninstall.sh          # inverse, same guard
  examples/
    hyprland.conf.snippet
  meson.build
  README.md
  KNOWLEDGE.md            # this file (per-project copy or symlink)
  .gitignore              # build/, *.so
```

- **B1** Build entry is `scripts/build-linux.sh`; standalone, exits
  non-zero on missing dependencies. Output `libNAME.so` is left in
  `build/`. Do **not** copy the artifact elsewhere from inside the
  build script - `install.sh` does the deploy.
- **B2** Windows build script intentionally **not** present - Hyprland
  is Linux-only.
- **B3** No CLAUDE.md or extra docs unless the user asks. The README +
  KNOWLEDGE.md + per-source comments are the doc surface.

## C - meson.build essentials

```meson
project('hypr-X', 'cpp', version: '0.1.0',
  default_options: ['cpp_std=c++26', 'buildtype=release',
                    'warning_level=2', 'b_lto=false'])

hyprland   = dependency('hyprland')
pangocairo = dependency('pangocairo')   # only if you call renderText()

add_project_arguments(
  ['-fPIC', '-Wno-unused-parameter', '-Wno-missing-field-initializers'],
  language: 'cpp')

shared_library('hypr-X',
  sources: [...],
  dependencies: [hyprland, pangocairo],
  name_prefix: 'lib',
  install: false,
  cpp_args:  ['-fno-gnu-unique'],
  link_args: ['-Wl,--unresolved-symbols=ignore-all'])
```

- **C1** `dependency('hyprland')` resolves headers + transitive deps via
  `/usr/share/pkgconfig/hyprland.pc`. It already lists cairo, drm, egl,
  hyprlang, hyprutils, pixman, etc.
- **C2** Add `dependency('pangocairo')` only if you call
  `g_pHyprOpenGL->renderText()`. The Hyprland header pulls cairo but
  not pango.
- **C3** Two **load-bearing** flags for plugin shared objects:
  - `cpp_args: ['-fno-gnu-unique']` - STB_GNU_UNIQUE symbols can't be
    `dlclose()`d. Without this flag, plugin reload leaks the old code
    forever.
  - `link_args: ['-Wl,--unresolved-symbols=ignore-all']` - Hyprland API
    symbols (`HyprlandAPI::*`, `g_pCompositor`, `g_pHyprOpenGL`,
    `g_pHyprRenderer`, ...) do not live in any `.so` we can link
    against. They are inside the Hyprland binary and resolve lazily at
    `dlopen()` time. Without this flag the link step fails with
    hundreds of "undefined reference" errors.
- **C4** `b_lto=false` is intentional. LTO across the plugin boundary
  has burned us on prior projects (symbol dropping mysteries).

## D - Required exported symbols

Hyprland looks these up by name in the loaded `.so`:

- **D1** `PLUGIN_API_VERSION` -> `std::string` returning
  `HYPRLAND_API_VERSION` (currently `"0.1"`).
- **D2** `PLUGIN_INIT(HANDLE)` -> `PLUGIN_DESCRIPTION_INFO`. Save the
  handle to a file-scope variable - you'll need it for nearly every
  API call (`g_phandle` is the convention).
- **D3** `PLUGIN_EXIT()` -> `void`. Optional but you basically always
  want it; see section R for the ordering pitfalls.
- **D4** `__hyprland_api_get_client_hash` is declared `inline` in the
  header. The compiler will eliminate it unless something references
  it. Call it once in PLUGIN_INIT (e.g. for the hash mismatch check)
  so the symbol is emitted and `visibility=default` exports it.
  Without this, Hyprland refuses to load the plugin with a hash
  mismatch error.

All four entry points must be `APICALL EXPORT` (= `extern "C"
__attribute__((visibility("default")))`). The macros are in
`<hyprland/src/plugins/PluginAPI.hpp>`.

## E - Header pitfalls

- **E1** Two `CConfigValue` classes coexist in scope:
  - `Hyprlang::CConfigValue` - the *value owner* used in
    `HyprlandAPI::addConfigValue(handle, name, Hyprlang::CConfigValue{...})`.
  - `::CConfigValue<T>` - the *reader template* in
    `<hyprland/src/config/ConfigValue.hpp>`, used to read at runtime.
  Always **fully qualify** `Hyprlang::CConfigValue` at the
  `addConfigValue` call site to disambiguate.
- **E2** Default-value casting: defaults must match the Hyprlang base
  type:
  - int -> `(Hyprlang::INT) 200`
  - str -> `(Hyprlang::STRING) "Sans"`
  - flt -> `(Hyprlang::FLOAT) 1.5`
- **E3** Reading a value at runtime: prefer
  `HyprlandAPI::getConfigValue(g_phandle, name)`; cast the static-ptr
  to the matching Hyprlang type. Wrap in a small templated helper:
  ```cpp
  template <class T> T cfg(const char* name, T fallback) {
      auto v = HyprlandAPI::getConfigValue(g_phandle, name);
      if (!v) return fallback;
      // ...specialize per T (INT/STRING/FLOAT)...
  }
  ```
- **E4** For `STRING`, the static-ptr returns `Hyprlang::STRING` (a
  `const char*`). Always wrap in `std::string{}` to copy before
  storing.

## F - Event subscription (modern API)

- **F1** Use `Event::bus()->m_events.<group>.<name>.listen(handler)`
  from `<hyprland/src/event/EventBus.hpp>`. The old
  `g_pHookSystem->hookDynamic` is deprecated.
- **F2** `listen()` returns a `CHyprSignalListener` which **must be
  kept alive** in plugin state - when destroyed, the listener
  unregisters automatically. Keep them as members of a long-lived
  state struct.
- **F3** Common signals we've used:
  - `config.preReload` () -> wipe plugin's per-config state before
    reparse.
  - `config.reloaded` () -> log / invalidate caches.
  - `window.open` (PHLWINDOW)
  - `window.close` (PHLWINDOW)
  - `window.title` (PHLWINDOW) - title changed.
  - `window.class_` (PHLWINDOW) - class/app-id changed. Note
    underscore in the name (`class` is reserved).
  - `render.pre` (PHLMONITOR) - schedule damage here for animations.
  - `render.stage` (eRenderStage) - fires multiple times per frame.
- **F4** Inside a `render.stage` callback the active monitor is
  reachable via `g_pHyprOpenGL->m_renderData.pMonitor.lock()`.

## G - Drawing on top of everything

Two tactics depending on whether you draw per-monitor (overlay) or
per-window (decoration):

- **G1** **Per-monitor overlay** (e.g. screen-edge HUD): hook
  `render.stage` and act on `RENDER_LAST_MOMENT`. At this point all
  windows + top/overlay layer surfaces are in the framebuffer, GL
  context is bound, you have one last chance to draw. Used by
  `hello1`.
- **G2** **Per-window decoration**: subclass `IHyprWindowDecoration`
  and attach via `HyprlandAPI::addWindowDecoration(handle, window,
  std::move(deco))`. Used by `hypr-tagger`. See section P for the full
  interface.
- **G3** Coordinates: monitor pixel space. Use `mon->m_pixelSize`, not
  `m_size` (latter is logical/scaled). For window-relative draws,
  combine `win->m_realPosition->value()`,
  `win->m_realSize->value()`, `win->m_floatingOffset`, and the
  workspace `m_renderOffset->value()` (skip when `win->m_pinned`),
  then translate by `mon->m_position` and multiply by
  `mon->m_scale`.
- **G4** Drawing primitives on `g_pHyprOpenGL`:
  - `renderRect(CBox, CHyprColor, SRectRenderData{round, roundingPower, ...})`
  - `renderTexture(SP<CTexture>, CBox, STextureRenderData{a, overallA, ...})`
  - `renderBorder(CBox, CGradientValueData, SBorderRenderData{...})`
- **G5** `renderText(text, color, pt, italic, family, maxWidth,
  weight)` -> `SP<CTexture>`. Does Pango+Cairo internally and uploads
  to a GL texture. Cache the result; rebuild only when (text, size,
  family, color, weight) changes. Texture pixel size is `tex->m_size`.
- **G6** No native text outline. Cheap workaround: render a second
  outline-colored text texture and stamp it 8x offset by N px around
  the foreground draw.

## H - Colors & boxes

- **H1** `CHyprColor(uint64_t argb)` - ARGB packed (0xAARRGGBB).
  Component constructor: `CHyprColor(r, g, b, a)` with floats 0..1.
- **H2** `color.modifyA(newAlpha)` returns a copy with replaced alpha
  - the natural way to fade premultiplied colors.
- **H3** `CBox{x, y, w, h}` from `<hyprutils/math/Box.hpp>`, doubles.
  `.round()` snaps to integer pixel positions (use after computing
  layout so adjacent boxes share edges cleanly).

## I - Dispatchers & hyprctl

- **I1** `HyprlandAPI::addDispatcherV2(handle, "ns:name", handler)` -
  handler is `SDispatchResult(*)(std::string)`. The string is the rest
  of the keybind line; trim whitespace yourself. Wrap your manager
  methods in free trampolines:
  ```cpp
  SDispatchResult dispFoo(std::string a) {
      return manager().dispatchFoo(std::move(a));
  }
  ```
- **I2** `SDispatchResult` has `success` and `error` fields. Returning
  `{.success=true, .error="msg"}` lets `hyprctl dispatch` print the
  warning text without aborting the keybind chain - useful for "no
  active window" / "rule-tagged, no-op" cases.
- **I3** `HyprlandAPI::registerHyprCtlCommand(handle, SHyprCtlCommand{
  .name="ns", .exact=true, .fn=...})` - fn is
  `std::string(eHyprCtlOutputFormat, std::string)`. Hand back JSON
  when `fmt == FORMAT_JSON`, plain text otherwise. Keep both formats
  consistent (same fields, just different rendering).
- **I4** `addNotificationV2(handle, {{"text", str}, {"time",
  uint64_t(2500)}, {"color", CHyprColor(...)})` - dictionary-based;
  great for "I'm alive" pings during development.

## J - Animation timing

- **J1** Hyprland renders only when something is damaged. While you
  animate, schedule a damage per frame: in `render.pre`, call
  `g_pHyprRenderer->damageMonitor(mon)` if your animation is active.
  But: do **not** unconditionally damage every frame - that triggers a
  render livelock and on NVIDIA crashes the compositor outright.
- **J2** `std::chrono::steady_clock` for monotonic ms timestamps.
  Don't mix monotonic and wall-clock for animation math.
- **J3** Auto-hide pattern: `shownAt` + `fadeMs` + `holdMs` -> start
  fade-out; `fadeOutStart` + `fadeMs` -> fully invisible. When alpha
  hits 0, set `visible=false` and clear per-show overrides.

## K - Logging convention

- **K1** App-internal logs: NDJSON to stderr **and** to
  `~/.cache/<plugin>.log`. Hyprland captures plugin stderr in its own
  log; the cache file lets users `tail -f` without launching from a
  terminal.
- **K2** One JSON object per line. Keys we use: `ts` (ms epoch),
  `plugin`, `level` (`info`/`warn`/`error`/`debug`), `event` (short
  verb), optional `detail`.
- **K3** Open the log in `PLUGIN_INIT` (after the API hash check),
  close in `PLUGIN_EXIT`. Log every dispatcher and every state
  transition - it's how you debug live in a session you can't afford
  to crash.

## L - Hyprlang custom keywords

For declarative plugin config beyond simple scalars (presets, rules,
labels, ...):

- **L1** Register: `HyprlandAPI::addConfigKeyword(handle,
  "plugin:<name>:<keyword>", handler, Hyprlang::SHandlerOptions{})`.
- **L2** Handler signature: `Hyprlang::CParseResult(const char*
  command, const char* value)`. Return `{}` on success; on error build
  via `r.setError("hypr-X: <reason>")`. The error surfaces in
  `hyprctl reload` output and in Hyprland's notification.
- **L3** Custom keywords accumulate state across reload calls.
  Listen on `config.preReload` and clear your state vector(s) before
  the new config lines come in - otherwise reload doubles entries.
- **L4** Comma-split with backslash escape: keywords like `rule = ...`
  often need to embed commas inside regex args. Implement a small
  tokenizer that respects `\,`:
  ```cpp
  std::vector<std::string> splitArgs(const char* v) {
      // accumulate; on '\,' append literal ','; on bare ',' push token; trim.
  }
  ```
- **L5** When parsing regex match clauses (key:regex), translate
  leading PCRE-style `(?i)` / `(?m)` to `std::regex::icase` /
  `std::regex::multiline` flags - std::regex uses ECMAScript flavor
  and rejects inline modifiers. Document this clearly so users don't
  get confused by "looks like regex but doesn't behave".

## M - Window decorations (IHyprWindowDecoration)

For per-window overlays (badges, tags, indicators):

- **M1** Subclass `IHyprWindowDecoration` from
  `<hyprland/src/render/decorations/IHyprWindowDecoration.hpp>`.
  Methods to implement:
  - `getPositioningInfo()` -> `SDecorationPositioningInfo`. For
    overlays use:
    - `policy = DECORATION_POSITION_ABSOLUTE`
    - `edges = 0`
    - `priority = 10000` (high; draw on top of borders/titles)
    - `desiredExtents = {{0,0},{0,0}}` (don't push the window)
    - `reserved = false`
  - `onPositioningReply(SDecorationPositioningReply)` - no-op for
    absolute zero-extent.
  - `getDecorationType()` -> `DECORATION_CUSTOM`.
  - `getDecorationLayer()` -> `DECORATION_LAYER_OVER` (top layer).
  - `getDecorationFlags()` -> `DECORATION_NON_SOLID`.
  - `getDisplayName()` -> stable string for `hyprctl` listings.
  - `updateWindow(PHLWINDOW)` -> typically just `damageEntire()`.
  - `damageEntire()` -> `g_pHyprRenderer->damageBox({pos, size})` of
    the host window.
  - `draw(PHLMONITOR, float a)` -> see section N - **do not** draw
    directly here in 0.54+; push an `IPassElement` instead.
- **M2** Attach: `HyprlandAPI::addWindowDecoration(g_phandle, window,
  std::move(uniqUniquePtr))`. Returns bool; on false, the window
  rejected the deco (rare; log and bail).
- **M3** Detach: `HyprlandAPI::removeWindowDecoration(g_phandle,
  rawPtrToDeco)`. Keep the raw pointer somewhere when you attach -
  you'll need it.
- **M4** Track decorations via `PHLWINDOWREF` (weak) in your manager,
  not `PHLWINDOW` (shared). Otherwise the deco keeps the window
  alive and `window.close` never fires. `.lock()` to use.

## N - Render pass elements (Hyprland 0.54+)

The single most painful gotcha. As of 0.54+, calling
`g_pHyprOpenGL->renderTexture(...)` / `renderRect(...)` from inside
`IHyprWindowDecoration::draw()` is **silently dropped** because the
compositor is iterating its `CRenderPass` and only `IPassElement`
runs are honored.

- **N1** Subclass `IPassElement` from
  `<hyprland/src/render/pass/PassElement.hpp>`. Required overrides:
  - `void draw(const CRegion& damage)` - here you call
    `g_pHyprOpenGL->renderRect/renderTexture/...`.
  - `bool needsLiveBlur() / needsPrecomputeBlur()` - return false for
    plain overlays.
  - `const char* passName()` - **stable string identifying your pass
    class**. Used by `removeAllOfType()` (see R3). Must match the
    string you'll later pass to `removeAllOfType`.
  - `std::optional<CBox> boundingBox()` - your draw rect, used for
    damage tracking.
  - `CRegion opaqueRegion()` - usually `{}` unless you cover something.
- **N2** Construction pattern: bundle all draw inputs into an SData
  struct (already-translated boxes, colors, textures), move-construct
  the pass element with that SData, push:
  ```cpp
  g_pHyprRenderer->m_renderPass.add(
      Hyprutils::Memory::makeUnique<MyPassElement>(std::move(d)));
  ```
- **N3** From inside `IHyprWindowDecoration::draw()`: precompute the
  geometry, build the SData, push the IPassElement, return. Don't
  hold onto OpenGL state - the pass element runs later, in its own
  draw().
- **N4** Borders without stencil: 4 thin rects (top/bot/left/right)
  is good enough for tag-style decorations. Round each box with
  `.round()` so corners line up.

## O - Plugin lifecycle & unload safety

This is where you crash compositors if you're sloppy. Two killer
patterns:

- **O1** **Listener teardown ordering**. Lambdas captured by
  `Event::bus()->...listen(...)` point into your `.so` code. If a
  signal fires between `PLUGIN_EXIT` returning and the subsequent
  `dlclose`, the dispatch lands in unmapped memory -> SEGV. Solution:
  reset all `CHyprSignalListener` members **first** in `PLUGIN_EXIT`,
  before any other cleanup. They auto-unregister on destruction.
- **O2** **Pending pass elements**. `CRenderPass` queues
  `unique_ptr<IPassElement>` until the next `clear()`. If your
  `IPassElement` references a vtable from your `.so`, after `dlclose`
  the next `CRenderPass::clear()` invokes the destructor and SEGVs
  jumping into unmapped vtable. Crash trace looks like:
  `CMonitorFrameScheduler::onFrame -> CHyprRenderer::beginRender ->
  CRenderPass::clear`.
- **O3** **Fix for O2**: in `PLUGIN_EXIT`, after killing listeners,
  call `g_pHyprRenderer->m_renderPass.removeAllOfType("MyPassName")`
  - the string must exactly match what `passName()` returned. This
  drops any queued elements before they run their dtor.
- **O4** Order in `PLUGIN_EXIT`:
  1. log "exit"
  2. reset all listeners (`g_listeners = {}`)
  3. flush pending pass elements
     (`removeAllOfType("MyPassName")`)
  4. detach decorations / windows / etc.
  5. clear plugin state (config, caches)
  6. close logger
- **O5** Do **not** call `HyprlandAPI::removeWindowDecoration` after
  `g_phandle` is invalid. Either guard with a null check or sequence
  it before the handle goes stale.

## P - Deployment & dlopen pitfalls

- **P1** Hyprland uses `dlopen()` and tracks plugins by absolute path.
  `hyprctl plugin unload <full-path>` works; `hyprctl plugin unload
  hypr-X` returns "plugin not loaded" because path != name.
- **P2** **Never overwrite a `.so` that is currently mapped into a
  running process.** `cp` over a mmap'd file with default semantics
  truncates the same inode; the live mapping sees corruption ->
  SIGBUS or vtable jumps to garbage.
- **P3** **Safe deploy** = "unlink-then-write": `rm -f $TARGET; cp
  $SRC $TARGET` (or `install -m 0755`). The directory entry vanishes,
  the kernel keeps the deleted-but-mapped inode alive until the
  dlopen handle closes; the new file at the same path gets a fresh
  inode. Hyprland keeps using the old plugin until the next dlopen,
  the new one shows up cleanly on session restart.
- **P4** `install.sh` should scan `/proc/[0-9]*/maps` for the target
  path (literal + realpath) and refuse to copy when found. `--force`
  flag for overrides.
- **P5** XDG-compliant plugin dir convention:
  `~/.local/share/hyprland/plugins/`. The parent
  `~/.local/share/hyprland/` is created by Hyprland at first run.
- **P6** Hyprland inotify-watches `hyprland.conf` (and sourced
  files) and auto-reloads on save. Useful for live config tweaks. But:
  a fresh `plugin = ...` line only takes effect on the next session
  start - the loader doesn't re-evaluate the plugin list on reload.

## Q - Hyprland data access reference

Useful symbols / globals encountered:

- **Q1** `g_pCompositor` - top-level compositor singleton.
  - `g_pCompositor->m_windows` -> `vector<PHLWINDOW>` of all
    currently known windows. Iterate at PLUGIN_INIT-end to retro-tag
    pre-existing windows.
- **Q2** `g_pHyprRenderer` - render coordinator.
  - `g_pHyprRenderer->m_renderPass` -> `CRenderPass`; `.add(...)` to
    push pass elements, `.removeAllOfType(name)` to flush.
  - `g_pHyprRenderer->damageBox(CBox)` /
    `damageMonitor(PHLMONITOR)` - schedule redraws.
- **Q3** `g_pHyprOpenGL` - GL state + drawing primitives.
  - `m_renderData.pMonitor.lock()` -> active PHLMONITOR while inside
    a render.stage callback.
- **Q4** Active focus: `Desktop::focusState()->window()` -> PHLWINDOW
  or null. From `<hyprland/src/desktop/state/FocusState.hpp>`.
- **Q5** Window fields (`PHLWINDOW`):
  - `m_class`, `m_title`, `m_initialClass`, `m_initialTitle` -
    strings.
  - `m_realPosition->value()`, `m_realSize->value()` - animated
    floats; the "what to draw at right now" position.
  - `m_floatingOffset` - additional offset for floating windows.
  - `m_pinned`, `m_workspace` (-> `m_name`, `m_renderOffset`),
    `m_pPID`, `m_parent` (`->parent()` accessor).
- **Q6** Monitor fields (`PHLMONITOR`):
  - `m_pixelSize` (pixel space), `m_size` (logical),
  - `m_position`, `m_scale`.
- **Q7** `PHLWINDOW` = shared_ptr-like (locked); `PHLWINDOWREF` =
  weak_ptr-like. Always store `PHLWINDOWREF` in plugin state to avoid
  pinning windows; `.lock()` to PHLWINDOW for use.
- **Q8** `Hyprutils::Memory::makeUnique<T>(args...)` -> the project's
  `std::unique_ptr` substitute, used for `addWindowDecoration` and
  pass elements.

## R - Reusable patterns

- **R1** Single state singleton (`Manager& manager()`) that owns the
  tagged/decorated entities, listener handles, and per-config caches.
  No work done at static-construction time - defer to `PLUGIN_INIT`.
- **R2** Trampoline dispatchers: free `SDispatchResult dispFoo(...)`
  forwarding to `manager().dispatchFoo(...)`. Required because
  `addDispatcherV2` takes a function pointer.
- **R3** Per-window state lookup via `std::vector<TaggedX>` + linear
  `find_if` on `t.window.lock() == w`. With < ~100 tagged windows
  this is faster than a hash map and saves you the iterator-stability
  headache.
- **R4** Texture cache invalidation: store the (label, fg, fontPt)
  tuple alongside the cached `SP<CTexture>`. Rebuild only on tuple
  change.
- **R5** Style snapshot at attach time: copy
  `Manager::Defaults` (padX/padY/font*) into the decoration so a
  later config reload can update without races. Reload triggers a
  re-attach via the listener.

## S - Headers I touched (cheat sheet)

```
<hyprland/src/Compositor.hpp>                       g_pCompositor
<hyprland/src/event/EventBus.hpp>                   Event::bus()
<hyprland/src/helpers/Color.hpp>                    CHyprColor
<hyprland/src/helpers/memory/Memory.hpp>            Hyprutils::Memory::makeUnique
<hyprland/src/helpers/math/Math.hpp>
<hyprland/src/desktop/Workspace.hpp>
<hyprland/src/desktop/view/Window.hpp>              PHLWINDOW, PHLWINDOWREF
<hyprland/src/desktop/state/FocusState.hpp>         Desktop::focusState()
<hyprland/src/plugins/PluginAPI.hpp>                HyprlandAPI::*, APICALL EXPORT
<hyprland/src/render/Renderer.hpp>                  g_pHyprRenderer
<hyprland/src/render/OpenGL.hpp>                    g_pHyprOpenGL, renderRect/Text/Texture
<hyprland/src/render/Texture.hpp>                   CTexture, SP<CTexture>
<hyprland/src/render/decorations/IHyprWindowDecoration.hpp>
<hyprland/src/render/pass/PassElement.hpp>          IPassElement
<hyprlang.hpp>                                      Hyprlang::CParseResult, INT/STRING
<hyprutils/math/Box.hpp>                            CBox
```

`grep -r <symbol> /usr/include/hyprland/` is the authoritative way
to find what you need - the headers are decent as documentation.
This project pre-authorizes Hyprland header research, no permission
needed.

## T - Build / load / debug loop

- **T1** Build: `./scripts/build-linux.sh` -> `build/libhypr-X.so`.
- **T2** First-time deploy:
  ```
  ./scripts/install.sh --target=$HOME/.local/share/hyprland/plugins
  ```
- **T3** In `hyprland.conf`:
  ```
  plugin = /home/<you>/.local/share/hyprland/plugins/libhypr-X.so
  ```
  Or split into a sourced file (see hypr-tagger's `hypr-tagger.conf`
  pattern).
- **T4** Iterate: edit code -> rebuild -> ideally session-restart
  before redeploy. Live `hyprctl plugin unload <full-path>` +
  `plugin load <full-path>` works **only** if you got section O
  right. If you didn't, you crash the session. Test unload safety
  early and often.
- **T5** Tail logs while iterating:
  `tail -f ~/.cache/hypr-X.log` in a side terminal.
- **T6** "Plugin loaded" notification on startup is worth the 5
  lines of `addNotificationV2` boilerplate - it tells you instantly
  whether your `.so` made it past the hash check and into init.

## U - Things that have gone wrong, in one line each

- Forgetting `__hyprland_api_get_client_hash` reference -> hash
  mismatch error on every load.
- Skipping `-fno-gnu-unique` -> "successful" reload but old code
  stays mapped forever.
- Direct `g_pHyprOpenGL->render*()` from
  `IHyprWindowDecoration::draw()` -> draws are silently swallowed,
  decoration is "loaded but invisible".
- Not flushing pending pass elements on PLUGIN_EXIT -> compositor
  crashes one frame after `plugin unload`.
- Overwriting a mapped `.so` with default `cp` -> SIGBUS in
  Hyprland on next page fault.
- Storing `PHLWINDOW` (not `PHLWINDOWREF`) in plugin state -> windows
  never reported as closed.
- Listener members destroyed AFTER state cleanup in PLUGIN_EXIT ->
  signal fires into freed memory before dlclose.
- Damaging unconditionally every frame in `render.pre` -> render
  livelock; on NVIDIA, hard compositor crash.

## V - Open questions / not yet validated

- **V1** Multi-monitor with mixed scales not exhaustively tested.
  `m_pixelSize` should be correct, but fractional scaling needs a
  real device check.
- **V2** Outline pass still uses 8 stamp draws of a second text
  texture. A single-pass distance-field shader would be the proper
  fix.
- **V3** Hyprctl JSON status output isn't validated against
  downstream consumers (waybar, etc.) - we emit raw strings, not
  schema-versioned.
- **V4** No automated test harness for plugin code yet. End-to-end
  is "deploy and observe"; fragile but unavoidable since the
  test runner would need a real compositor.

---

Update this file when you discover a new pitfall - it's load-bearing
documentation for future sessions, not aspirational.
