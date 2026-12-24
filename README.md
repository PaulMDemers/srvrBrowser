# srvrBrowser

A ground-up C11 browser engine for SrvrOS, designed to embed in applications on SrvrOS, macOS, Windows and Linux. **Local browsing runs on macOS.** It renders local HTML, CSS and 24-bit BMP images, with a resizable SrvrUI window and navigation history. The [embedding package](#embed-or-test) also supports offscreen rendering without SDL. A separate [local script preview](#run-a-scripted-page-in-a-window) runs trusted examples. An optional build can [browse a controlled HTTPS test site](#try-the-loopback-https-site) on this Mac.

## Run on macOS

From this directory, use the standalone SrvrUI checkout next door. The build needs CMake 3.21+, a C11 compiler and SDL3 3.2+ with its CMake package. The toolkit's tests also need Python 3.9+. No SrvrOS checkout or VM is needed.

```sh
cmake -S ../SrvrUI -B build/deps/ui -DCMAKE_BUILD_TYPE=Debug \
  -DSRVRUI_BUILD_SDL3=ON -DCMAKE_INSTALL_PREFIX="$PWD/build/deps/install"
cmake --build build/deps/ui --parallel 4
cmake --install build/deps/ui
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/install"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/srvr-browser tests/fixtures/first-page.html
```

Try `./build/srvr-browser examples/harbour.html` for clickable fragments. Press Tab or Shift+Tab to focus a link and Enter to follow it. Try `./build/srvr-browser examples/night-train.html` for a longer article. Resize the window to reflow the text. Scroll with the wheel, arrow keys, Page Up or Page Down. Outside form controls, Space and Shift+Space also scroll, and Home and End jump to the limits. The viewer chooses 1× or 2× backing at startup. To override it, pass `--density 1` or `--density 2` before the path.

Run `./build/test_wpt_baseline third_party/wpt` to compare the [pinned rendering tests](docs/implementation-plan.md#pinned-reftest-baseline) offline. The runner compares 298 static pairs at 1× and 2×, including [static XHTML references](docs/implementation-plan.md#static-xhtml-input), and reports pixel differences. For [HTML, CSS, JavaScript and DOM coverage](docs/implementation-plan.md#parallel-specification-work), run `ctest --test-dir build -R '^(html|xhtml|page|css|css_budget|stacking|stacking_paint|grid|wpt_grid_cap|grid_cap_paint|grid_col_flex|grid_col_flex_paint|wpt_grid_col_flex|grid_row_flex|grid_row_flex_paint|wpt_grid_row_flex|grid_rows|grid_rows_paint|wpt_grid_rows|grid_fraction|grid_fraction_paint|wpt_grid_fraction|grid_explicit|grid_explicit_paint|wpt_grid_explicit|grid_text|grid_text_paint|wpt_grid_text|grid_min|grid_min_paint|grid_fixed|grid_fixed_paint|wpt_grid_fixed|grid_max|grid_max_paint|grid_negative|grid_negative_paint|wpt_grid_negative|grid_lines|grid_lines_paint|wpt_grid_lines|grid_flow|grid_flow_paint|grid_auto|grid_auto_paint|wpt_grid_auto|grid_short_paint|wpt_grid_short|grid_minmax|grid_minmax_paint|wpt_grid_minmax|grid_fr|grid_fr_paint|wpt_grid_fr|grid_percent|grid_percent_paint|wpt_grid_percent|flex_factor|flex_factor_paint|flex_sizing|flex_percent|flex_percent_paint|wpt_flex_geometry|percent_width|percent_width_paint|wpt_percent_width|percent_height|percent_height_paint|wpt_percent_height|inset_percent|inset_percent_paint|wpt_inset_percent|inset_height|inset_height_paint|wpt_inset_height|abs_items|abs_items_paint|absolute|absolute_style|wpt_absolute|absolute_paint|has|filtered_nth|wpt_has|script_has|logical|wpt_logical|hue|named_color|percent_spacing|negative_margin|visibility|visibility_flow|visibility_paint|visible_overflow|alpha_paint|background_clip|image|script|script_decimal262|script_unary|script_dom|script_class_list|wpt_class_list|wpt_class_string|wpt_class_value|wpt_class_item|wpt_class_length|wpt_replace|wpt_toggle|script_selectors|wpt_query|query_paint|script_mutation|script_siblings|script_paint|wpt_dynamic_sibling|wpt_baseline)$' --output-on-failure`.

Run `ctest --test-dir build -R '^(stacking|stacking_paint|css|wpt_baseline)$' --output-on-failure` to check [stacking contexts](docs/implementation-plan.md#stacking-contexts), clipped links, script-driven changes and the signed `z-index` cases.

Run `ctest --test-dir build --output-on-failure -R '^(card_reflow|grid_span_contribution|selector_escape|class_list_index|wpt_class_item|html_button_scope)$'` to check the [spanning grid card](docs/implementation-plan.md#spanning-grid-card-and-live-class-lists), escaped selectors, indexed class-list access and nested button recovery.

The [numeric grid placement tests](docs/implementation-plan.md#numeric-grid-placement) cover overlapping links, spans, gaps and trailing implicit tracks. [Negative lines and locked items](docs/implementation-plan.md#negative-lines-and-locked-items) add tracks before the explicit grid and fill open cells in CSS order. The [grid auto-placement tests](docs/implementation-plan.md#column-auto-placement) switch from row to column flow and verify the painted cells and link targets after a script changes the implicit column pattern. The [fractional grid tests](docs/implementation-plan.md#fractional-fixed-grid-tracks) check row and column edges through zoom. The [fixed maximum tests](docs/implementation-plan.md#min-content-minimums-with-fixed-maximums) cover intrinsic minimums on both axes and verify that link targets move with the tracks. The [flexible column tests](docs/implementation-plan.md#min-content-minimums-for-flexible-columns) cover min-content minimums, overflow and reflow after [assigning to a class list](docs/implementation-plan.md#assigning-and-reading-a-class-list-as-a-string). The [mixed flexible row tests](docs/implementation-plan.md#flexible-rows-alongside-auto-rows) change grid templates through [`classList.value`](docs/implementation-plan.md#reflecting-the-class-attribute) and verify the updated pixels and link targets. The [explicit auto row tests](docs/implementation-plan.md#explicit-auto-rows) check wrapped text, margins, percentage heights and row alignment. The [explicit auto column tests](docs/implementation-plan.md#explicit-auto-columns) check how content, gaps and alignment determine column widths. The [grid track tests](docs/implementation-plan.md#percentage-grid-tracks) cover percentage columns and rows, gaps, alignment and resize. The [positioned child tests](docs/implementation-plan.md#absolute-children-of-flex-and-grid-containers) cover overlays, wrapping, gaps and stacking in flex and grid layouts. The [opposing inset tests](docs/implementation-plan.md#opposing-insets-and-automatic-height) include overlays whose height depends on later siblings. The [percentage inset tests](docs/implementation-plan.md#percentage-insets) cover absolute and relative offsets, including grid areas and automatic margins. The [width](docs/implementation-plan.md#fractional-percentage-widths) and [height](docs/implementation-plan.md#percentage-heights) tests compare percentage sizing in normal flow, flex rows and absolute layers. Run `ctest --test-dir build -R '(^abs_items|inset_height|inset_percent|percent_height|percent_width)' --output-on-failure` for geometry, pixels and link targets before and after scripted reflow.

The [absolute length tests](docs/implementation-plan.md#absolute-css-lengths) compare `1in`, `2.54cm`, `25.4mm`, `101.6Q`, `6pc`, `72pt` and `96px`. Try `ctest --test-dir build -R absolute --output-on-failure` to check parsing, layout, zoom and link hits.

## Zoom and reading controls

Try `./build/srvr-browser examples/observatory.html`. Press Command+Plus or Command+Minus to change page zoom between 50% and 300%. Command+0 restores 100%. Zoom reflows the article while leaving the toolbar and Find controls at their usual size. The site toolbar or single-file window title shows the current zoom when it differs from 100%. Control also works for these shortcuts.

### Select and find text

Drag across text to select it, including links. A click still follows a link. Use Command+A to select all, Command+C to copy and Command+F to open Find. Type to reveal the first match. Enter and Shift+Enter step forward and back. Toggle **Match case** for exact case. Escape closes Find and leaves the selected text available to copy. Press Escape again to clear it. Command+G or F3 repeats a search. Control works in place of Command.

Run `./build/srvr-browser examples/field-record.html` to try [wrapping long filenames](docs/implementation-plan.md#wrapping-long-words). At 320px wide, the recording link spans two lines. Find **OrchardGate_20261107_061500** across the break or drag over the entire filename and widen the window. Clicking either line jumps to the recording notes. In the archive folder below, Find **Novembre/EntréeDuVerger** across a wrapped line.

Run `./build/srvr-browser examples/ferry.html` for [Evening crossings](docs/implementation-plan.md#alignment-and-named-references). The timetable centers its heading and lines up the departure times on the right. Narrow the window, follow **Boarding notes**, check **Ticket packed** and zoom in. **Back to departures** returns to the heading. Find **18:20** to match a colon written as `&colon;` in the source.

Try [ordered lists](docs/implementation-plan.md#ordered-list-numbering) with `./build/srvr-browser examples/countdown.html`. The first list counts down from five to sunrise at zero. The next jumps from one to ten, continues at eleven and ends at fifteen. Narrow the window and find **first light** across the wrap. Choose **Back to the start** at the bottom to return to the heading.

Selection and page fields keep [grapheme clusters](docs/implementation-plan.md#portable-grapheme-boundaries) together. Backspace removes a letter and its combining accent in one step, including in atlas-only builds.

For a multilingual sample, run `./build/srvr-browser examples/languages.html`. Narrow the window and search for **山の上に細い雲**. The Mac viewer uses Core Text for runs outside the SrvrUI font atlas, including the Find field. Paragraphs still flow left to right. See the [current language support](docs/implementation-plan.md#multilingual-text) for limits.

## Try a checklist

Run `./build/srvr-browser examples/checklist.html`. Click a box or its label. Tab moves from the first link through the two enabled checkboxes to the final link. Shift+Tab reverses the order. Press Space to toggle the focused box or Enter to follow a link. Resize or zoom to see the labels wrap while your choices stay in place. The staff-only item is disabled. The [checklist](docs/implementation-plan.md#checkboxes-and-activation) keeps changes in memory until a new document loads.

## Edit a local observation log

Run `./build/srvr-browser examples/logbook.html`. Click **Where were you?** or press Tab. Drag over the location or press Command+A to replace it. Tab to the next field and type a note. Try Shift+Left and Shift+Right to select text, then Command+C, X or V to copy, cut or paste. Home and End move within the field. Escape cancels an active composition. Control also works for shortcuts.

The [single-line fields](docs/implementation-plan.md#single-line-text-fields) retain up to 1,024 UTF-8 bytes each. Resizing and zooming keep edits. Opening Find moves input to the search bar. Page search excludes field values. The log is in memory and has no save or submit action.

Try [field length checks](docs/implementation-plan.md#text-field-lengths) with `./build/srvr-browser examples/tag.html`. Type **OW** and press Enter. Try **OWL-NEST** and press Enter again. The viewer keeps the entire edit and explains which limit applies. Replace it with **OWL** to preview the report. Run `./build/srvr-script-preview examples tag.html` to see a live count as you type.

Try `./build/srvr-browser examples/readonly.html` for a [read-only station ID](docs/implementation-plan.md#read-only-text-fields). Select **Ridge-07** and press Backspace. The selection stays intact. Press Enter, type **Sam** in the observer field and press Enter again. Both fields contribute to the 29-byte preview.

## Choose sky conditions

Run `./build/srvr-browser examples/conditions.html`. Click **Cloud cover** or Tab twice and press Space. The menu opens on the current choice. Use the arrows to highlight a different entry. Press Enter to confirm or Escape to cancel. A click outside dismisses the menu. With the menu closed, Up and Down change the choice immediately. Tab continues to the checkbox.

The [single-choice menu](docs/implementation-plan.md#single-choice-menus) uses SrvrUI's popup. Try opening it in a short window and scrolling to the last row. The page keeps its position while the menu scrolls.

## Preview a field report

Run `./build/srvr-browser examples/report.html`. Edit **Viewing spot**, choose the cloud cover and toggle **Moon visible**. Click **Preview report** or focus it with Tab and press Space or Enter. Pressing Enter from the text field also previews the form.

The [offline preview](docs/implementation-plan.md#submit-buttons-and-form-encoding) shows the method and byte count of the encoded form. Press Escape to dismiss it. Local files and directory sites never send or save form data.

Run `./build/srvr-browser examples/required.html` to try [required fields](docs/implementation-plan.md#required-fields). Click **Preview report** with the form empty. Enter a viewing spot, choose a sky condition, check **I checked the sky** and try again. The viewer takes you to the first missing answer on each attempt.

## Browse a local site

```sh
./build/srvr-browser --site examples/site index.html
```

Follow **The long way around**, then the link to **Light study**. Navigate with Back, Forward and Reload or use Command+[ / Command+] / Command+R. Alt+Left, Alt+Right and F5 also work. The light study deliberately references a missing image to show fallback text and a warning.

Open **Framing the hills** from the journal or run `./build/srvr-browser --site examples/site framing.html`. Resize the page to compare a proportional image, a matted print, a centered crop and a clipped strip. Click the first image to jump to the crop. The [image sizing notes](docs/implementation-plan.md#responsive-images-and-clipping) list the supported CSS and remaining limits.

Follow **Walk the West Ridge** from the framing study or run `./build/srvr-browser --site examples/site ridge.html`. The **Route** link jumps to the guide. The image underneath opens the framing study. Try both by keyboard or pointer. At 320 pixels wide, zoom from 125% to 150% to see **Route** move above the caption. The [positioning](docs/implementation-plan.md#positioning-and-stacking) and [media query](docs/implementation-plan.md#width-media-queries) notes describe the supported CSS.

For the reading samples, run `./build/srvr-browser --site examples/almanac index.html`. The article uses [inherited line spacing](docs/implementation-plan.md#inherited-line-height). At 100% zoom, its 16px paragraphs advance 26px per line and the quotation advances 24px. Resize the centered column or zoom in, then follow **observation key** for a preformatted log and **Station guide** to compare two stops. At 600 CSS pixels the stops switch from a stack to a [flex row](docs/implementation-plan.md#flex-rows). Select across both columns and resize the window to check the reading order.

Choose **All entries** in Station guide or run `./build/srvr-browser --site examples/almanac directory.html`. The [directory grid](docs/implementation-plan.md#grid-layout) switches to two columns at 560 CSS pixels. Press Tab to visit the entries in reading order. **Sketch at dusk** takes you directly to the exercise in the article.

A single path grants access only to that document and its fragments. With `--site`, the first argument selects a trusted directory and the second is a relative URL within it. Site mode enables local links, linked CSS and uncompressed 24-bit BMP images. The Mac host rejects symlinks under the selected directory and requests that climb above it. Only use trusted, stable local trees. These file and folder modes stay offline in every build. Scripting remains disabled.

The [M1 HTML and CSS subset](docs/first-page.md#supported-document-and-style-behavior) is the baseline for both modes. Each HTML or CSS file is limited to 1 MiB.

## Try the loopback HTTPS site

After building standalone SrvrUI above, configure a separate build with libcurl 7.85 or later. The test server needs Python 3.9+ with SSL and an OpenSSL command line that supports `req -addext`. The Mac checks used Homebrew OpenSSL on `PATH`.

```sh
cmake -S . -B build-https -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/install" -DSB_ENABLE_LOOPBACK=ON
cmake --build build-https --parallel 4
ctest --test-dir build-https --output-on-failure -R https
python3 tests/https_server.py --viewer ./build-https/srvr-browser /start
```

The [fixture](tests/https_server.py) starts a server on a temporary port, supplies its test CA file to the viewer and removes the keys on exit. It leaves system trust settings unchanged. The viewer follows a redirect, then loads a stylesheet and a four-color image. Follow **Slow page** and resize the window while it loads. Press Escape or click **Stop** to stay on the original page. **Retry page** returns a 503 the first time. Click **Retry** in the toolbar to load the recovered page, then **Back** to return.

Use this mode only with trusted test content. The [transport](include/srvr_browser/curl.h) is limited to one explicitly chosen HTTPS origin at `127.0.0.1`. The [M5 notes](docs/implementation-plan.md#m5-verification) describe the supported URLs, resource types and tests.

### Send a report to the test server

```sh
python3 tests/https_server.py --viewer ./build-https/srvr-browser /form
```

Use sample data. Edit the report and click **Send report**. The temporary server checks the form and directs the viewer to a receipt. Back reloads the original form with its initial values. Refreshing the receipt never sends the form again.

To try cancellation, use `/form-slow` in place of `/form`. Press Escape or click **Stop** after submitting. Your edits remain available. **Delivery unknown** means the server may already have processed the request. Only a new submission can send those values again. See [controlled form submission](docs/implementation-plan.md#controlled-form-submission) for the limits.

## Inspect page accessibility

```sh
./build/inspect_page examples/report.html 320
./build/inspect_page examples/checklist.html
```

The [inspector](examples/inspect.c) prints roles, names, document coordinates, control states and supported actions. The optional width defaults to 800. It opens a single local document with the SrvrUI atlas and needs no display. It omits text field contents and selected values from the listing. The [portable accessibility API](include/srvr_browser/accessibility.h) also exposes live values and actions to an embedder.

### Try the Mac accessibility bridge

After the [standalone SrvrUI build](#run-on-macos), this opt-in configuration adds Objective-C and AppKit to the Cocoa viewer. The AppKit checks open real windows. The keyboard check needs a foreground window and reports a skip if the Mac cannot provide one.

```sh
cmake -S . -B build-appkit -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/install" -DSB_ENABLE_APPKIT=ON
cmake --build build-appkit --parallel 4
ctest --test-dir build-appkit -R '^appkit' --output-on-failure
./build-appkit/srvr-browser examples/report.html
```

The [native page group](apps/viewer/appkit.m) exposes labelled controls, links, headings, static text and images. Focus **Viewing spot** and select part of the text. The field exposes its live selection and caret location to AppKit. Try replacing the selection, opening **Cloud cover**, ticking **Moon visible** and activating **Preview report**. The offline result appears as static text. Native accessibility queries and actions can be tested directly in the process. VoiceOver speech and navigation still need a separate check. The site toolbar and Find remain outside the group.

For a manual check with VoiceOver and a physical input method, open `./build-appkit/srvr-browser examples/tag.html`. Focus **Field tag (required)** and type **ow**. Start a composition and cancel it with Escape. The field should still contain **ow**. Press Return and listen for **Use at least 3 characters**. Add **l** and press Return again. Listen for the 14-byte offline preview. Record any missing or repeated announcements separately from the automated results.

## Run a scripted page in a window

After the [Mac build](#run-on-macos), run these commands from the browser checkout. The preview is a separate test executable. Use only trusted local pages and sample form data. The standard `srvr-browser` viewer continues to ignore scripts.

```sh
cmake --build build --target srvr-script-preview test_script_timers test_script_window test_script_window_errors test_script_controls test_script_report_window --parallel 4
ctest --test-dir build -R '^script_(timers|window|window_errors|preview_cli|controls|report_window)$' --output-on-failure
./build/srvr-script-preview examples script-exposure.html
```

1. In [Exposure timer](examples/script-exposure.html), press **Preview record** before starting. The page asks you to start the timer.
2. Check **Start a five-second timer**. The [script](examples/script-exposure.js) updates the countdown each second with `remaining -= 1`. Narrow the window through 540px to see the [padding](docs/implementation-plan.md#relative-lengths-and-background-colors) change. Uncheck to cancel or reset. With the keyboard, use Tab or Shift+Tab to move focus and Space to toggle.
3. After **Complete**, click **Preview record** or focus it and press Return. The bottom strip shows the offline POST body `time=5s`. Escape dismisses the strip. No record is saved or sent.

To try a page that reads live form values, open the [observing log](examples/script-report-form.html).

```sh
./build/srvr-script-preview examples script-report-form.html
```

The [script](examples/script-report-form.js) starts with **Moon / clear**. Clear **Target** and press **Preview record** to see **Choose a target**. Enter **Mars** and choose **Hazy**. The summary changes to **Mars / hazy**. Preview again to see **Ready to record** and the offline body `target=Mars&sky=hazy`. Widen the window if the strip cuts off the body.

The command takes a directory and a page path relative to it. The page must name at least one supported [deferred script](docs/architecture.md#deferred-local-script-host). Try `script-submit.html` for a checkbox and submit button or `script-cancel.html` for a first click that rolls back. Setup errors go to the terminal. Callback failures also appear in the window. The [desktop host](docs/architecture.md#interactive-script-preview) requires a Unix build with `BUILD_TESTING` and `SB_BUILD_VIEWER` enabled. It has no remote or cross-page navigation mode.

## Evaluate a local script

The experimental [C11 interpreter](include/srvr_browser/script.h) runs independently of SrvrUI and the browser. Build it with CMake and a C compiler.

```sh
cmake -S . -B build-script-release -DSB_SCRIPT_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-script-release --parallel 4
ctest --test-dir build-script-release --output-on-failure
./build-script-release/sb-script examples/observation.js
./build-script-release/sb-script examples/observations-loop.js
./build-script-release/sb-script examples/observations-function.js
./build-script-release/sb-script examples/observations-message.js
./build-script-release/sb-script examples/observations-object.js
./build-script-release/sb-script examples/observations-catch.js
./build-script-release/sb-script examples/observations-error.js
```

| Example | What it does | Expected output |
| --- | --- | --- |
| [Arithmetic](examples/observation.js) | Calculate a total | `number: 27` |
| [Loop](examples/observations-loop.js) | Count clear hours twice with a `for` loop | `number: 8` |
| [Function](examples/observations-function.js) | Call `scoreHours(3, 3)` | `number: 12` |
| [Message](examples/observations-message.js) | Build a label with accented characters | `string: "Nuit \u00e9toil\u00e9e: 3"` |
| [Object](examples/observations-object.js) | Increment a count through an alias | `string: "Night 3"` |
| [Catch](examples/observations-catch.js) | Recover a message from a thrown object | `string: "No observations yet"` |
| [Runtime error](examples/observations-error.js) | Catch a missing binding and read the error name | `string: "Cannot show report: ReferenceError"` |

The runner reports the script’s completion value, which can be `undefined`. A failure reports its category and zero-based byte offset on standard error. For an optional comparison against Node, run `node tests/compare_script.mjs ./build-script-release/sb-script`. Append `--generated` to run 3,000 reproducible programs instead of the fixed cases.

The [current subset](docs/architecture.md#standalone-script-evaluation) handles [decimal fractions and exponents](docs/implementation-plan.md#decimal-script-literals), [prefixed integer literals](docs/implementation-plan.md#prefixed-integer-literals) and [numeric separators](docs/implementation-plan.md#numeric-separators), arithmetic including [exponentiation](docs/implementation-plan.md#exponentiation), [bitwise operators and shifts](docs/implementation-plan.md#bitwise-operators), comparisons, short-circuit operators, conditional expressions, [comma expressions and declaration lists](docs/implementation-plan.md#comma-expressions-and-declaration-lists) with block-scoped `let` and `const`, [prefix and postfix updates](docs/implementation-plan.md#update-expressions), assignment, [arithmetic compound assignment](docs/implementation-plan.md#arithmetic-compound-assignment) and [logical assignment](docs/implementation-plan.md#logical-assignment), `if`/`else`, `while`, [`do…while`](docs/implementation-plan.md#do-while-loops) and [classic `for` loops](docs/implementation-plan.md#classic-for-loops) with `break` and `continue`. Scripts can declare named functions, pass anonymous functions as arguments at script scope and recurse. Use `typeof` to check for a missing global and `void` to discard the value of an expression that has side effects. Use explicit semicolons after variable declarations, expression statements, returns, throws and loop jumps. The default limits allow 128 active calls and 100,000 steps. Quoted UTF-8 strings support escapes, concatenation, comparison and `.length` in UTF-16 units. Use `sb_script_result_dispose` to release a string returned to C.

Plain objects support named data properties, dot access and [computed reads and writes](docs/implementation-plan.md#computed-property-access). A `try` block can catch explicit throws and supported runtime reference and type errors with `catch (name)`. Resource limits, cancellation and unsupported operations still terminate the call. [Sparse array literals](tests/test_script_array.c) support indexed access, length changes and `Array.isArray`. Arrays support [push and pop](tests/test_script_array_methods.c), [includes and indexOf](tests/test_script_array_search.c), [slice](tests/test_script_array_slice.c) and [join for supported primitives](tests/test_script_array_join.c). Nested functions, prototypes, `finally` and browser APIs are unsupported. Scripts in HTML remain inert in both viewers.

### Call a script more than once

Run `./build-script-release/script_realm` to try the [C embedding example](examples/script_realm.c). It initializes the same source in two independent realms and prints `A 1`, `A 2` and `B 1`. Each realm keeps its own counter. Use `sb_script_realm_create` once, call a named function with `sb_script_realm_call` and release the environment with `sb_script_realm_destroy`. Use [sb_script_realm_eval](include/srvr_browser/script.h) to evaluate another source in the same global environment. Each file is compiled independently. On error, `source_index` identifies the script and `offset` gives the byte within it. The first script has index zero. Named host calls accept no arguments. Dispose each string result separately.

### Update a local document from a script

In a browser build with testing enabled, the experimental [document API](include/srvr_browser/script_dom.h) binds a separate script to an already loaded page. The [checkbox example](tests/test_script_events.c) reads the [status paragraph](examples/script-events.html) with `document.getElementById('status')`. It checks the element’s identity, ID, classes and text across a resize. Scripts can also use [attribute reads](docs/implementation-plan.md#attribute-selectors-and-dom-reads) such as `element.hasAttribute("hidden")` and `element.getAttribute("data-id")`. The test host cancels the first click and accepts the next. The change handler updates the report from “Pending” to “Accepted observation” and enlarges it with a CSS class.

Use [selector queries](docs/implementation-plan.md#dom-selector-queries) to find elements without IDs. The [paint example](tests/test_query_paint.c) finds a panel with `document.querySelector(':scope > body > .panel')`, selects its second item and uses `closest()` to reach the panel from a nested element. Changing its class reverses the links and opens gaps between them when the host flushes the update. The [grid example](tests/test_query_all_paint.c) saves a static list with `querySelectorAll()`, updates both items and compares the result with a fresh query before and after publication.

To hide a panel while keeping its space, apply `visibility: hidden` and set `visibility: visible` on any child that should stay on screen. The [visibility example](tests/test_visibility_paint.c) keeps the middle link clickable as the panel disappears. See [CSS visibility](docs/implementation-plan.md#css-visibility) for the effects on focus, search and selection.

```sh
cmake -S . -B build
cmake --build build --target test_script_dom test_script_selectors test_wpt_query test_query_paint \
    test_script_events test_script_mutation \
    test_script_listeners test_script_delivery test_script_event_object test_script_submit \
    test_script_callbacks test_script_timers test_script_microtasks test_script_paint --parallel 4
ctest --test-dir build -R '^(wpt_query|query_paint|script_(dom|selectors|events|mutation|listeners|delivery|event_object|submit|callbacks|timers|microtasks|paint))$' --output-on-failure
./build/test_script_paint examples/script-events.js examples/script-report.html \
    build/pending.ppm build/accepted.ppm build/complete.ppm
```

The last command loads a [local page](examples/script-report.html) and its [separately supplied script](examples/script-events.js) in the [offscreen SrvrUI host](tests/test_script_paint.c). It saves three frames. The first shows “Pending”. Activating the checkbox changes the report to “Accepted”. A timer and a microtask then change it to “Complete”. The host advances a test clock by 25 milliseconds, so no wall-clock wait is required.

The host forwards the live at-target event with `sb_script_dom_dispatch_with_flags` and returns the flags to the view. It publishes staged updates with `sb_script_dom_flush` and runs at most one due timer with `sb_script_dom_pump`. Use `sb_script_dom_checkpoint` to drain microtasks after setup or named calls. [Listener delivery](docs/architecture.md#element-event-listeners) and [timer delivery](docs/architecture.md#timers-and-microtasks) drain their own microtasks. The current [update API](docs/architecture.md#staged-document-updates) supports up to 32 distinct elements per batch outside buttons, selects and options. Classes can change on `p`, `div`, `span` and `a` elements. Anchor text and destinations stay fixed. Set `className` on a container or an empty element to [restyle related elements](docs/implementation-plan.md#sibling-selectors-and-container-classes). Setting `textContent` requires an element that originally had a single text child.

Replacing the page or destroying its view invalidates the realm and prevents queued work from reaching a new page. The host still owns and destroys the realm. Both viewers keep scripts disabled.

### Load a deferred script from HTML

On this Mac, start the same offscreen test from [one HTML file](examples/script-deferred.html). The test opens the `examples` directory and finds [script-events.js](examples/script-events.js) through the page’s `<script defer src="script-events.js"></script>` tag. Run these commands from the browser checkout with testing enabled.

```sh
cmake --build build --target test_deferred test_script_local test_script_paint test_script_submit_paint --parallel 4
ctest --test-dir build -R '^(deferred|script_(local|paint|deferred_paint|ordered_paint|cancel_paint|submit_paint))$' --output-on-failure
./build/test_script_paint --local examples script-deferred.html \
    build/pending.ppm build/accepted.ppm build/complete.ppm
```

The test checks the three frames against static reference pages. It reloads the HTML, checks that the old timer cannot fire and activates the new checkbox. For the [two-file example](examples/script-ordered.html), run `./build/test_script_paint --local examples script-ordered.html`. The [first script](examples/script-state.js) queues an anonymous callback. It checks `typeof reportText` before changing “Starting” to “Pending”. Its microtask runs before the [second script](examples/script-events.js) defines the controls. Both files share one document and one global environment.

The [local test host](docs/architecture.md#deferred-local-script-host) accepts up to eight deferred classic scripts in a trusted directory. It reads only the page and its scripts. An error stops setup and leaves the static page readable. Inline, asynchronous and module scripts remain unsupported. Opening these pages in the ordinary viewer shows their static content.

### Cancel an action from JavaScript

Run both examples from the same Mac build. The last three arguments are optional paths for the SrvrUI frames.

```sh
./build/test_script_paint --cancel examples script-cancel.html \
    build/pending.ppm build/accepted.ppm build/complete.ppm
./build/test_script_submit_paint examples \
    build/form.ppm build/required.ppm build/ready.ppm
```

On the [checkbox page](examples/script-cancel.html), a [click listener](examples/script-cancel.js) sees the proposed checked state and calls `event.preventDefault()` on the first click. The host checks that the checkbox and pixels revert. The second click goes through, even though the listener returns `false`.

On the [form page](examples/script-submit.html), the [anonymous submit listener](examples/script-submit.js) checks `event.submitter` and the checkbox. The script checks for the required document and event methods with `typeof` and uses `return void event.preventDefault()` to cancel while returning `undefined`. The first attempt shows “Confirm observation”. The host checks the box and tries again. The page then shows “Ready to record” and the host prints the encoded body `moon=yes&action=record` for `/observations`. The whole example runs offline. No request is sent.

## Render a page in a child process

This macOS experiment opens trusted local HTML in a read-only SrvrUI window or writes a PPM image. The parent reads the file. A fresh child runs the engine and returns rendered pixels. The parent publishes a frame only after receiving a complete reply and observing a successful exit. Keep each host beside `srvr-renderer` in the same trusted build directory. **The child runs under your account with no OS sandbox.** Remote content stays disabled.

For the window, use the desktop build above with `BUILD_TESTING=ON` and `SB_BUILD_VIEWER=ON`.

```sh
cmake --build build --parallel 4 --target srvr-render-window test_renderer_window \
  test_renderer_window_errors test_renderer_window_reload test_renderer_window_replace
ctest --test-dir build -R '^renderer_window' --output-on-failure
./build/srvr-render-window tests/fixtures/first-page.html
```

Shrink the window to 320 × 240 and scroll to “Twelve” with the wheel, arrow keys, Page Down or End. Home returns to the top. Edit and save the HTML file, then choose **Reload** or press Command-R. The window keeps displaying the current page until the replacement is ready, then shows the new page from the top. Scrolling and resizing alone use the displayed copy.

Use **Stop** or Escape to cancel. If the file is unavailable or the renderer fails, the last complete page and position stay visible. Restore the file and choose **Retry** or press R to read it again. The three-second renderer timeout starts after the local file read. Use trusted local files and directories throughout the session. Subsequent reloads follow the original path, including replacement files and symbolic links.

For an offscreen image, use the command below. This path also works with `SB_BUILD_VIEWER=OFF` and an SDL-free SrvrUI installation.

```sh
cmake --build build --parallel 4 --target srvr-render test_render_wire test_renderer test_renderer_cancel \
  test_renderer_paint test_renderer_queue test_renderer_queue_file test_renderer_reload_stress test_renderer_usage
ctest --test-dir build -R '^render' -E '^renderer_window' --output-on-failure
./build/srvr-render tests/fixtures/first-page.html > build/field-notes.ppm
./build/srvr-render tests/fixtures/first-page.html 320 240 150 > build/scrolled.ppm
./build/srvr-render examples/report.html 720 600 > build/report.ppm
```

The default viewport is 800 × 600. Give both width and height to change it, followed by an optional nonnegative vertical scroll offset. The input limit is 1 MiB. The largest viewport is 1024 × 768 at 1× density. The [child](apps/renderer/main.c) uses the standalone font atlas. It has no external resource loader, scripting or form interaction. The host writes diagnostics to standard error. Start with a fresh output path because shell redirection truncates the file before the renderer runs.

Both process previews limit [CSS matching and painting work](docs/architecture.md#renderer-process-boundary) per frame. Large groups of selectors or many overlapping layers can trigger **Page rejected** even for small files. The window keeps the last complete frame. Reduce the selector groups or the number of visible layers, save the file and choose **Retry**. The ordinary local viewer keeps its existing limits.

These experimental programs require `BUILD_TESTING=ON`. Python 3.9+ enables extra protocol and command-line checks. Run `ctest --test-dir build -V -R '^renderer_(usage|reload_stress)$'` to see the child CPU time and peak resident bytes for two local workloads. See the [process boundary](docs/architecture.md#renderer-process-boundary) for failure and cancellation behavior.

### Try the macOS XPC renderer

This optional experiment renders the same **trusted local files** through a bundled [XPC service](docs/architecture.md#macos-xpc-renderer). It uses the standalone atlas, accepts the same dimensions and scroll offset as `srvr-render`, and writes a PPM. Use a separate Release build from the repository root after installing SrvrUI as above.

```sh
cmake -S . -B build-xpc -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/install" \
  -DBUILD_TESTING=ON -DSB_BUILD_VIEWER=OFF -DSB_ENABLE_XPC=ON
cmake --build build-xpc --parallel 4 --target renderer_xpc_bundle
ctest --test-dir build-xpc -R '^renderer_xpc' --output-on-failure
preview=./build-xpc/xpc/Release/SrvrRender.app/Contents/MacOS/SrvrRender
"$preview" tests/fixtures/first-page.html 320 240 150 > build-xpc/scrolled.ppm
```

With Python 3.9+ available, the bundle target also builds the child renderer. The [pixel comparison](tests/check_renderer_parity.py) checks 20 views of nine local pages, including [Evening crossings](examples/ferry.html) on both sides of its 440px breakpoint. Run `ctest --test-dir build-xpc -R '^renderer_xpc_parity$' --output-on-failure` to repeat just this check. A mismatch reports the page, viewport, scroll position and first differing pixel.

To try the same service in a SrvrUI window, use the SDL3 build of SrvrUI and enable the viewer. Launch the executable inside the bundle so it can find the service.

```sh
cmake -S . -B build-xpc-desktop -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/install" \
  -DBUILD_TESTING=ON -DSB_BUILD_VIEWER=ON -DSB_ENABLE_XPC=ON
cmake --build build-xpc-desktop --parallel 4 --target renderer_xpc_bundle
ctest --test-dir build-xpc-desktop -R '^renderer_xpc' --output-on-failure
window=./build-xpc-desktop/xpc/Release/SrvrRenderWindow.app/Contents/MacOS/SrvrRenderWindow
"$window" tests/fixtures/first-page.html
```

The XPC window supports the [same scrolling, reload and recovery controls](#render-a-page-in-a-child-process) as `srvr-render-window`. Stop cancels the wait. The service checks for disconnects during CSS matching, during painting and between rendering stages. It can still finish work already in progress. If you see **Renderer busy**, both the running and waiting slots are occupied. The window keeps the last complete page and its scroll position. Choose **Retry** or press R once the service is available. The window never switches renderers.

Keep each app bundle intact. The build signs the generated service and host copies locally with ad hoc signatures. No distribution certificate is required. Only the service has the App Sandbox entitlement. The host still has normal access to local files. The test service must be denied access to a marker file that the test client reads outside its bundle. This check covers one file.

## Embed or test

Install the [0.1 development package](docs/embedding.md) from the [Mac build](#run-on-macos). The [standalone consumer](examples/embed/main.c) links the installed library and renders two independent views to a PPM file. The host accepts an in-page link, declines an external navigation, resizes the surviving view and creates another after shutdown.

```sh
prefix="$PWD/build/sdk"
cmake --install build --component Development --prefix "$prefix"
samples="$prefix/share/srvrBrowser/examples"
deps="$prefix;$PWD/build/deps/install"
cmake -S "$samples/embed" -B build/client -DCMAKE_PREFIX_PATH="$deps"
cmake --build build/client
./build/client/embed build/views.ppm
```

The viewer build also installs a complete [windowed example](cmake/ViewerExample.cmake.in). The following commands build it independently with the atlas renderer, check pointer and keyboard navigation and open a local page.

```sh
cmake -S "$samples/viewer" -B build/reader -DCMAKE_PREFIX_PATH="$deps"
cmake --build build/reader --parallel 4
ctest --test-dir build/reader --output-on-failure
./build/reader/srvr-browser "$samples/viewer/harbour.html"
```

### Build without SDL

For an offscreen-only application, use an SrvrUI installation configured without SDL. The commands below build a Release package with macOS font fallback and no test executables. The C++17 [consumer check](tests/package/smoke.cpp) exercises the public C interface from a separate project. Use `-DEMBED_CORETEXT=OFF` in the last configure step to exercise just the core without even looking up SrvrUI.

```sh
ui="$PWD/build/deps/headless-install"
sdk="$PWD/build-package/prefix"
cmake -S ../SrvrUI -B build/deps/headless -DSRVRUI_BUILD_SDL3=OFF \
  -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$ui"
cmake --build build/deps/headless --parallel 4
cmake --install build/deps/headless
cmake -S . -B build-package -DCMAKE_PREFIX_PATH="$ui" -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_VIEWER=OFF -DSB_ENABLE_CORETEXT=ON -DBUILD_TESTING=OFF
cmake --build build-package --parallel 4
cmake --install build-package --component Development --prefix "$sdk"
cmake -S tests/package -B build-package/cxx -DCMAKE_PREFIX_PATH="$sdk;$ui" -DEMBED_CORETEXT=ON
cmake --build build-package/cxx
./build-package/cxx/smoke
```

### Source checkout

The [core API](include/srvr_browser/view.h) accepts bytes and a text measurement callback. The [SrvrUI binding](include/srvr_browser/srvrui.h) supplies metrics and paints into a borrowed canvas. The [site API](include/srvr_browser/site.h) exposes pending requests, cancellation, completions and history to the host. The [two-view example](examples/two_views.c) is a second consumer of the public headers. Run `./build/two_views build/two.ppm` for its offscreen output. The [viewer](apps/viewer/viewer.c) owns local I/O, the window and scroll state.

The portable binding uses the bundled SrvrUI atlas and its replacement glyph. On macOS, link `srvr_browser_coretext` and use [`sb_srvrui_create_coretext`](include/srvr_browser/coretext.h) for system fallback. In a fresh build, `SB_ENABLE_CORETEXT` defaults to the viewer setting. Use `-DSB_ENABLE_CORETEXT=OFF` to test the atlas-only viewer, or `-DSB_BUILD_VIEWER=OFF -DSB_ENABLE_CORETEXT=ON` for offscreen system fonts without SDL.

| Read | What it covers |
| --- | --- |
| [Architecture](docs/architecture.md) | Ownership, layout and rendering pipeline, host services and platform boundaries |
| [Embedding](docs/embedding.md) | Installed targets, compatibility, dependency notices and host lifecycle |
| [Implementation plan](docs/implementation-plan.md) | Milestones and platform acceptance gates |
| [First page](docs/first-page.md) | Fixture, expected measurements and [verified results](docs/first-page.md#m1-verification) |
