# Embedding srvrBrowser 0.1

The **Development** component supplies static C11 libraries, public headers, a CMake package and example source. The first supported use is a trusted local document on macOS. A host supplies bytes and decides what a link may open. This package includes no network transport, interpreter, sandbox or browser process. The site API also describes controlled loopback requests for hosts that provide a transport. Nothing in the core opens a connection.

## Use the installed package

Give CMake 3.21 or newer the installation prefixes of srvrBrowser and the same standalone SrvrUI used to build it. The sample below assumes a C executable with an existing `main.c`.

```cmake
cmake_minimum_required(VERSION 3.21)
project(Reader LANGUAGES C)
find_package(SrvrBrowser 0.1 CONFIG REQUIRED COMPONENTS srvrui)
add_executable(reader main.c)
target_link_libraries(reader PRIVATE SrvrBrowser::srvrui)
```

| Component and imported target | Headers under `srvr_browser/` | Host responsibility |
| --- | --- | --- |
| `core` → `SrvrBrowser::core` | `view.h`, `site.h`, `accessibility.h`, `version.h` | Supply a text measurement function. This component alone needs no toolkit at consumption time. |
| `srvrui` → `SrvrBrowser::srvrui` | Also `srvrui.h` | Supply a canvas backed by host-owned pixels. The target links the core and `SrvrUI::srvrui`. |
| `coretext` → `SrvrBrowser::coretext` | Also `coretext.h` | On macOS, use `sb_srvrui_create_coretext` for system font fallback. The target includes the renderer and required Apple frameworks. |

The default lookup loads the renderer. To use a custom text backend, request only `COMPONENTS core`. For optional macOS support request `COMPONENTS srvrui OPTIONAL_COMPONENTS coretext` and test `TARGET SrvrBrowser::coretext`. Use matching headers and archives from one installation. CMake accepts compatible patch releases in the requested major and minor series. `version.h` exposes `SB_VERSION_STRING` and numeric `SB_VERSION_MAJOR`, `SB_VERSION_MINOR` and `SB_VERSION_PATCH`. Rebuild clients when switching versions. No stable binary ABI is promised. In a C++ translation unit include `srvr_browser/srvrui.h` before standalone toolkit headers so the canvas functions have C linkage.

## Own the event loop

1. Create a view on its owner thread. Pass null limits for defaults or adjust a copy of `sb_default_limits()`. Check for allocation failure. A custom measurement context must outlive its view.
2. Pass a byte buffer and its length to `sb_view_load_html`. The call borrows it only until return. Call `sb_view_layout` with the available width in logical pixels. A failed load preserves the prior document. A failed layout preserves the prior layout for that document. For an atomic navigation and layout, prepare a separate view before swapping it into the host.
3. Initialize a `desk_canvas` with `desk_canvas_init` or `desk_canvas_init_scaled`. The stride counts physical 32-bit pixels. Paint with `sb_srvrui_paint` using a logical frame whose width matches the layout, plus a vertical scroll offset. Keep the buffer alive through painting and presentation. The browser keeps no pointer to it. Reflow after width or zoom changes. Clamp scroll to the document height minus the visible height, with a minimum of zero.
4. Route host input to the appropriate view. Use `sb_srvrui_target_at` for logical canvas coordinates, `sb_view_focus_next` for keyboard focus and `sb_view_activate` for activation. Check the action before following a link or encoding a form. The host decides whether to honor a request. The observer runs synchronously. Defer navigation and destruction until dispatch returns.
5. For linked local pages use `sb_site_create`, `sb_site_open`, `sb_site_next` and `sb_site_complete`. The host services pending requests and applies its own directory policy. Complete requests on the owner thread with the original request identity. Respect each request’s byte limit. Repaint after successful commits and expose failures to the caller.
6. Retire document handles on replacement. Copy borrowed strings before later view operations. Cancel outstanding work, destroy the site before its borrowed view and then release the view with `sb_view_destroy`. No global engine initialization or shutdown is needed.

## Samples and dependencies

The installed `examples/embed` directory builds a two-view consumer. It accepts an optional PPM output path. Set `EMBED_CORETEXT=ON` to use the Mac renderer. The optional `examples/viewer` project builds a local SDL3 window using the SrvrUI font atlas. Open `harbour.html` to exercise fragment navigation or `report.html` to preview a form. Neither sample runs page scripts.

SrvrUI is supplied separately. Its SDL-enabled CMake package also resolves SDL3. Use a toolkit built with `SRVRUI_BUILD_SDL3=OFF` for a fully SDL-free offscreen installation. Keep relative GNU install directories and move the whole prefix when relocating a package. Use a fresh prefix when changing available features. A sanitizer build requires its compiler’s sanitizer runtime.

The browser’s combining-mark ranges use Unicode data. The HTML name table uses [WHATWG data](https://html.spec.whatwg.org/entities.json). The package installs `UNICODE-LICENSE.txt` and `WHATWG-LICENSE.txt` under `share/licenses/srvrBrowser` by default. SrvrUI carries the DejaVu font notice and, for SDL builds, the SDL notice under `share/licenses/SrvrUI`. This is a local development package. A distribution license for the browser project has yet to be specified.
