# Phased implementation plan

[Architecture](architecture.md) · [First page specification](first-page.md)

## Current state on macOS

The [local viewer](../README.md#run-on-macos) opens a file in a SrvrUI window. The [embedding package](#local-embedding-package) also renders offscreen. Both use the standalone toolkit. SrvrOS and its dependency pins stay unchanged during Mac development.

| Area | What works today | Boundary |
| --- | --- | --- |
| M1–M4 · Local reading | [First page](first-page.md#m1-verification), [independent views](#m2-verification), [linked pages](#m3-verification) and the [reading corpus](#m4-verification) pass on macOS. Recent examples cover [relative lengths and background colors](#relative-lengths-and-background-colors), [line spacing](#inherited-line-height), [wrapping](#wrapping-long-words), [list numbering](#ordered-list-numbering), [alignment and character references](#alignment-and-named-references). | HTML, CSS and image support are subsets. |
| M5 · Network | A [controlled HTTPS site](#m5-verification) serves pages and accepts [form submissions](#controlled-form-submission). | Opt-in loopback origin only. |
| M6 · Interaction | [Checkboxes](#checkboxes-and-activation), [text fields](#single-line-text-fields), [length constraints](#text-field-lengths), [choice menus](#single-choice-menus), [required fields](#required-fields) and [offline submission](#submit-buttons-and-form-encoding) work together. The [accessibility API](#portable-page-accessibility) and [AppKit adapter](#mac-page-accessibility) expose the form [through the receipt](#accessible-field-ranges-and-submission). | One foreground test is intermittent. VoiceOver and physical input method checks are deferred. |
| M7 · Scripts | The [separate preview](#interactive-script-preview) runs trusted local scripts, including [timers](#timers-and-microtasks), [cancellable events](#listener-event-objects-and-cancellation) and [live control values](#live-control-values). | The ordinary viewer ignores scripts. |
| M8 · Process isolation | A [child process](#read-only-renderer-window) supports [reload and recovery](#reload-and-child-accounting). An experimental [XPC service](#sandboxed-offscreen-service) renders offscreen and in a [window](#xpc-window-preview) with [bounded admission](#bounded-service-work). Both transports limit [CSS matching](#css-matching-work) and [paint work](#paint-work) per frame. | Trusted test content only. |
| M9 · Embedding | The [0.1 development package](embedding.md) supplies a C API, static libraries and examples. | Local content on macOS. [Other targets](#platform-track) await native verification. |

The [interpreter](#standalone-script-evaluation) implements [update expressions](#update-expressions), [compound assignments](#arithmetic-compound-assignment), [control flow](#control-flow-and-block-scopes), [functions](#named-functions-and-calls), [strings](#strings-and-text-ownership), [objects](#plain-objects-and-collection), [exceptions](#explicit-exceptions), [runtime errors](#catchable-runtime-errors), [unary operators and callbacks](#unary-operators-and-anonymous-callbacks). A [persistent realm](#persistent-realms-and-view-events) can execute [multiple files](#ordered-scripts-in-one-realm) discovered through [deferred scripts](#deferred-local-script). The test host supports [DOM reads](#read-only-document-binding), [staged updates](#staged-document-updates) and [element listeners](#element-event-listeners).

See [Mac verification](#mac-verification-on-december-23-2026) for platform checks and [parallel compatibility verification](#parallel-compatibility-verification) for integrated results.

## Parallel specification work

Each track has a local test and a point where it meets another part of the engine. Run the joint [script paint check](../tests/test_script_paint.c) after changes to DOM publication, CSS defaults or painting.

| Track | Implemented slice | Evidence and remaining boundary |
| --- | --- | --- |
| HTML | [Static XHTML input](#static-xhtml-input), [alignment hints](#paragraph-alignment), [plaintext](#plaintext-and-optional-breaks), [non-void start tags](https://html.spec.whatwg.org/multipage/parsing.html#parse-error-non-void-html-element-start-tag-with-trailing-solidus), [textarea text](#textarea-text) and the [hidden attribute](https://html.spec.whatwg.org/multipage/interaction.html#the-hidden-attribute) | [Tree](../tests/test_html.c), [deferred scripts](../tests/test_deferred.c) and [focus](../tests/test_page.c). Foreign content and reveal-on-find remain open. |
| CSS | [Absolute lengths](#absolute-css-lengths), [visibility](#css-visibility), [relational selectors and filtered positions](#relational-selectors-and-filtered-positions), [logical and link selectors](#logical-and-link-selectors), [color functions and keywords](#css-color-functions-and-keywords), [attribute selectors](#attribute-selectors-and-dom-reads), [sibling selectors](#sibling-selectors-and-container-classes), [percentage margins and gaps](#percentage-margins-and-gaps), [signed margins and overflow](#signed-margins-and-overflow), [flex basis and factors](#flexible-lengths), [item order](#item-order-and-painting), [minimum sizes](#minimum-sizes-and-fit-content), [floats and clearance](#floats-and-clearance), [column directions](#flex-columns), [flex flow and content alignment](#flex-flow-and-content-alignment), [item alignment](#item-alignment), [linear gradients](#linear-gradients), [paragraph alignment](#paragraph-alignment), [text decoration](#text-decoration), [whitespace and character widths](#whitespace-and-character-widths), [structural selectors](#structural-selectors) and [backgrounds and borders](#borders-and-background-clipping) with `currentColor` and alpha | [Cascade](../tests/test_css.c) and [pinned comparisons](#pinned-reftest-baseline). Text colors still require full opacity. |
| Layout and paint | [Implicit grid tracks](#implicit-grid-tracks), [explicit grid shorthands](#explicit-grid-shorthands), [grid track minimums](#grid-track-minimums), [flexible grid tracks](#flexible-grid-tracks), [percentage grid tracks](#percentage-grid-tracks), [fractional flex factors](#fractional-flex-factors), [percentage flex bases](#percentage-flex-bases), [fractional percentage widths](#fractional-percentage-widths), [percentage heights](#percentage-heights), [percentage insets](#percentage-insets), [stacking contexts](#stacking-contexts), [opposing insets](#opposing-insets-and-automatic-height), [absolute children of flex and grid containers](#absolute-children-of-flex-and-grid-containers), [ordered flex and grid items](#item-order-and-painting), [flex growth and shrinkage](#flexible-lengths), [float placement](#floats-and-clearance), [flex columns](#flex-columns), [wrapped and reversed rows](#flex-flow-and-content-alignment), [flex and grid alignment](#item-alignment), [content distribution](#horizontal-content-distribution), [first-line indentation](#paragraph-alignment), [optional breaks](#plaintext-and-optional-breaks), [source-over painting](architecture.md#from-bytes-to-pixels) and [background clipping](../tests/test_background_clip.c) | [Pixel references](../tests/test_alpha_paint.c) at 1× and 2×. Group opacity is separate work. |
| JavaScript | [Object initializers](#object-initializers), [computed property access](#computed-property-access), [comma expressions and declaration lists](#comma-expressions-and-declaration-lists), [numeric separators](#numeric-separators), [prefixed integers](#prefixed-integer-literals), [bitwise operators](#bitwise-operators), [exponentiation](#exponentiation), [do-while loops](#do-while-loops), [logical assignment](#logical-assignment), [update expressions](#update-expressions) and [classic `for` loops](#classic-for-loops) | [Interpreter](../tests/test_script_unary.c) and [Node comparisons](../tests/compare_script.mjs). Primitive numeric conversion only. BigInt remains unsupported. |
| DOM | [Live class lists](#live-class-lists), [selector queries](#dom-selector-queries), [attribute reads](#attribute-selectors-and-dom-reads) and [staged text and class changes](#staged-document-updates) that trigger reflow and paint | [Mutation](../tests/test_script_mutation.c) and [scripted paint](../tests/test_script_paint.c). [Up to 32 targets per batch](../tests/test_script_batch.c), including [anchor classes](../tests/test_anchor_class_paint.c). [Classes on containers](#sibling-selectors-and-container-classes) can affect descendants and siblings. |

## Sequence

| Stage | What a user or embedder can do | Depends on |
| --- | --- | --- |
| [M1](#m1--render-a-local-page-on-macos) | Open, resize and scroll a locally rendered HTML page | Standalone SrvrUI and SDL3 |
| [M2](#m2--embed-two-independent-views) | Embed independent views, follow fragments and inspect a page offscreen | M1 |
| [M3](#m3--browse-a-local-site) | Navigate a folder of linked pages with stylesheets and images | M2 |
| [M4](#m4--read-real-documents) | Read varied, responsive documents and select text | M3 |
| [M5](#m5--load-a-controlled-https-site) | Load a controlled HTTPS site, cancel a request and recover from failure | M3 |
| [M6](#m6--interact-with-pages) | Use forms, keyboard navigation and accessible page controls | M4, plus M5 for remote submission |
| [M7](#m7--run-scripted-pages-in-a-test-environment) | Run locally authored JavaScript that responds to input and updates a page | M4 and the M6 event model |
| [M8](#m8--qualify-untrusted-browsing) | Browse a declared range of remote content in an isolated, recoverable session | M5–M7 and platform-specific isolation |
| [M9](#m9--ship-the-embeddable-library) | Integrate a versioned library and run the reference browser on qualified platforms | M2 API experience and platform gates for each supported profile |

Later stages give an order for resolving dependencies. Revisit the scope of each when its predecessor has evidence. In particular, remote loading and typography can progress independently after local navigation works. A [separate platform track](#platform-track) lets us test portability without waiting for JavaScript or starting OS work now.

## M1 — Render a local page on macOS

**Finish line.** A developer passes an HTML path to a small viewer. A native window titled *Field Notes* opens with the styled page from the [fixture](first-page.md#fixture). Resize it from 800 × 600 to 320 × 240, scroll to “Twelve” and return to the top. The same library renders into an offscreen buffer at both sizes. Editing a supported declaration or the text in the file changes the next launch.

This phase needs no browser toolbar, file dialog, link activation, external resources, JavaScript, network service or OS build. The page is real HTML and CSS read from disk. A prebuilt block list, static image or hard-coded sample layout cannot satisfy the check.

### Mac prerequisites and build

Use a C11 compiler, CMake, Python for the toolkit tests and SDL3 3.2 or later. Pin the revision in the test record so a later toolkit update is identifiable. Use a private install prefix inside the browser's ignored build directory to keep the two CMake projects and their test registrations independent.

These commands exercise the **existing toolkit** from the `srvrBrowser/` directory.

```sh
git -C ../SrvrUI rev-parse HEAD
cmake -S ../SrvrUI -B build/deps/ui -DCMAKE_BUILD_TYPE=Debug \
  -DSRVRUI_BUILD_SDL3=ON -DCMAKE_INSTALL_PREFIX="$PWD/build/deps/install"
cmake --build build/deps/ui --parallel 4
ctest --test-dir build/deps/ui --output-on-failure
cmake --install build/deps/ui
```

In the planning check on Apple Silicon, standalone SrvrUI `7ddcbd3` matched upstream main. AppleClang 21, CMake 4.4.0 and SDL 3.4.12 built the Debug library and all 46 toolkit tests passed in an isolated directory. A separate CMake consumer found the installed package, linked the SDL3 adapter, configured a viewport and read the bundled font metrics. The [M1 record](first-page.md#m1-verification) covers the native Cocoa viewer separately.

Build and run the browser with the commands below. Use the same prefix for the viewer and tests.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/install"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/srvr-browser tests/fixtures/first-page.html
```

Use `find_package(SrvrUI CONFIG REQUIRED)`. Build `srvr_browser_core` with no toolkit dependency. Link `srvr_browser_srvrui` to the core and `SrvrUI::srvrui`. Only the viewer and its event tests need `SrvrUI::srvrui_sdl3`. For a fully SDL-free configuration, install SrvrUI separately with `SRVRUI_BUILD_SDL3=OFF` and configure the browser with `-DSB_BUILD_VIEWER=OFF`. The SDL-enabled package discovers SDL during configuration even for a consumer that links just the portable library.

### Implementation order

Deliver one working path first, then broaden it until it meets the full [acceptance specification](first-page.md). Each step includes a check that diagnoses its own failures.

| Step | Work | Evidence before moving on |
| --- | --- | --- |
| 1. First text on screen | Add the build targets, ignored build outputs, CTest and a minimal viewer. Read one bounded file, tokenize a paragraph into a document node, lay out one line and draw it through SrvrUI. Share the view with a headless test. | Change `<p>Hello</p>` to a different word in the file. Both the window and offscreen output change. Close cleanly and report a missing path. |
| 2. Document structure | Add the fixture. Extend decoding, tokens, attributes, references, document wrappers, title extraction, stack recovery and inert content. Check limits during construction. | Tree dumps for the fixture, omitted wrappers, malformed tags, raw style text, inert scripts, invalid UTF-8 and EOF in each supported state. Parse without opening any further files. |
| 3. Styling | Parse embedded and inline CSS. Implement defaults, supported selectors, cascade, inheritance and hidden subtrees. Add computed-style inspection in tests. | Conflict cases distinguish normal and important declarations, specificity, source order and inline styles. Changing one class alters only its matched or inheriting content. |
| 4. Boxes and lines | Implement nested auto-width blocks, uniform padding, inline runs, whitespace, wrapping, forced breaks and measured baselines. Emit document-space fills, clips and text. | Compare exact box heights, fragment order and wrap points at both fixture widths. Narrow-to-wide-to-narrow returns the original geometry. |
| 5. Viewport and painting | Complete the SrvrUI binding. Handle logical resize, density, clipped painting, scroll, focus, expose and teardown. Route wheel and page keys once. | Full and tiled paints agree on a padded canvas at 1× and 2×. Guard pixels stay unchanged. Scroll and expose do not parse or reflow. Width changes reflow without parsing. |
| 6. Acceptance | Exercise the whole file-to-window path, failure handling and resource cleanup. Record build revisions and results. | Pass the [evidence matrix](first-page.md#acceptance-evidence), a second independently written file and negative tests. Capture native wide, narrow and scrolled views. |

**Test design.** Keep snapshots of parsed trees, computed styles and logical geometry human-readable. Compare selected fills and text bounds against independently derived expectations. Compare full and clipped pixels within the same renderer to catch stride or clipping bugs. Never generate the sole expected result from the implementation under test. Retain failure inputs and output differences.

**Failure checks.** Exercise empty input, an unreadable file, oversized input, deep nesting, a very long word, malformed CSS, allocation failure and repeated create/load/resize/destroy cycles. Run the parser, layout and headless suites with AddressSanitizer and UndefinedBehaviorSanitizer on the Mac. Confirm a failed replacement keeps the previous page usable. Check that closing a window releases its resources and idle windows wait for events.

**Exit decision.** Record the tested browser and SrvrUI revisions, toolchain, commands, native window observations and any skipped checks. A toolkit pass or SDL dummy driver alone cannot settle the native check. Keep M1 open until a person or native UI harness has verified the window, resize and scrolling on macOS.

## M2 — Embed two independent views

Build a second consumer outside the viewer target. Load different in-memory documents side by side, resize each pane and let the host route focus. Add anchor elements, link hit testing, fragment jumps, focus indication, Tab and Enter activation. Map screen points back through the viewport into document space. Expose navigation requests for the host to accept or decline. Keep filesystem decisions outside the engine.

**Exit** — both views render at nonzero origins, including when scrolled. Clicking a wrapped link or activating it by keyboard reaches the same target. A denied navigation preserves the page. Destroy either view and continue using the other. An offscreen consumer builds and runs without SDL installed using the core-only SrvrUI package.

## M3 — Browse a local site

Introduce a local site root selected by the host, URL resolution, relative links, Back, Forward, Reload, document titles and per-entry scroll restoration. Add a minimal SrvrUI navigation strip to the sample. Load linked CSS in document order and one image format through a bounded decoder. Include intrinsic sizing, alternative text, missing-resource diagnostics and layout invalidation when dimensions arrive.

Give the resource provider explicit request IDs, generations, completion and cancellation. Test with a fake provider that changes completion order. Handle paths with spaces and Unicode. Reject paths outside the granted root after decoding and filesystem resolution, including symlink escapes. Keep network loads disabled.

**Exit** — navigate a three-page fixture, return to the original scroll position, reload a changed stylesheet and recover from a missing image. A late response cannot change the current document. The same site works from an in-memory provider. File boundary tests pass on each active host.

## M4 — Read real documents

Choose a small, redistributable corpus of articles, reference pages and a responsive layout. Record the features each needs. Split this phase into independently testable increments.

1. Expand HTML recovery and default styles for headings, lists, links, preformatted text and semantic sections. Extend selectors and CSS values, margins, borders, widths, percentages and box sizing.
2. Add text selection, copying, search, zoom and a font path for general sizes and fallback. Evaluate shaping, bidirectional text, grapheme boundaries and line breaking with multilingual samples. Keep the original atlas fixtures reproducible.
3. Add replaced elements, overflow, positioning and stacking, then responsive media queries, flex and grid in order of actual fixture needs. Track unsupported cases by feature. Establish reference pages for each before calling it supported.

**Exit** — the declared corpus remains readable at narrow and wide widths with valid selection ranges and keyboard scrolling. Record unsupported features and the pass, fail and skip counts for a pinned set of relevant web-platform tests. Compare layout time, repaint cost and peak memory on the same machine and corpus before optimizing.

## M5 — Load a controlled HTTPS site

Start with a local test server and scripted responses. Define a host transport that can stream, cancel, report errors and enforce time and size limits without blocking the UI. Review the current transport and certificate APIs on each platform before selecting a library. Keep transport behind the same resource interface used by the local site.

Implement URL and origin handling, status and content-type policy, bounded redirects, verified TLS, navigation cancellation and visible retry. Deny unimplemented cross-origin operations. Keep credentials, persistent cookies, downloads and unrestricted Internet browsing disabled in this stage.

**Exit** — a controlled site loads HTML, CSS and an image. A slow request can be stopped while the window remains responsive. Tests cover redirects, invalid certificates, timeouts, oversized responses, stale completions and attempts to read local files. Record host-specific trust configuration. Acquiring a network connection alone does not qualify a platform.

## M6 — Interact with pages

Add DOM event propagation, default actions, pointer capture, focus order, keyboard activation, clipboard and text composition. Implement a small form with labels, text input, a checkbox, a button and a select menu. Use native SrvrUI capabilities where their behavior matches the page. Keep DOM values, validation and layout authoritative. Expose document roles, names, states and actions through a host accessibility adapter.

**Exit** — complete the form with pointer and keyboard, cancel composition, resize during editing and submit to a controlled endpoint. Assert event order and encoded values. Check the accessibility tree and native assistive behavior separately on each host. Record unsupported input methods and controls.

## M7 — Run scripted pages in a test environment

Develop the original interpreter separately and track language conformance independently from rendering. The static renderer remains usable with scripting disabled.

1. Build a standalone parser and interpreter for a declared ECMAScript subset. Start with values, expressions, lexical bindings, functions, objects, control flow and exceptions. Test lifetime management, stack limits and interruption before embedding.
2. Add document realms, identity-preserving DOM wrappers, event listeners, mutation invalidation and collection of unreachable objects. Specify how detached nodes survive while referenced. Test navigation and destruction with pending work.
3. Integrate classic script loading and ordering, tasks, microtasks, timers and rendering checkpoints. Extend language features against a pinned Test262 selection. Keep unsupported script types disabled.

**Exit** — a local page updates text and a class in response to a click, then schedules a second change. Assert callback order and the resulting layout. A runaway script can be interrupted, and navigation retires the old realm without delivering queued callbacks into the new page. Publish the supported language subset and outstanding failures.

### First interpreter checkpoint

The [first executable](../README.md#evaluate-a-local-script) evaluates a local source file and prints the last expression result or a diagnostic with a byte offset. A small starting case is `const minutes = 12; let total = minutes * 2; total = total + 3; total;` with expected result `27`. The runner owns file I/O. Keep the C11 evaluator independent of the viewer and give it only the supplied bytes, limits and a cancellation signal. Leave the existing [HTML script handling](../src/html/html.c) inert.

- Declare a restricted grammar with explicit statement terminators. Begin with ASCII names, decimal integer literals in an exact representable range, arithmetic precedence, parentheses, unary signs, lexical declarations and assignment. Reject unsupported syntax before any execution. Track [numeric literal grammar](https://tc39.es/ecma262/multipage/ecmascript-language-lexical-grammar.html#sec-literals-numeric-literals) and [operator evaluation](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-applystringornumericbinaryoperator) separately.
- Collect declaration names before execution and start them uninitialized. Check duplicate declarations, missing initializers, reads before initialization and assignments to constants. See [script evaluation](https://tc39.es/ecma262/multipage/ecmascript-language-scripts-and-modules.html#sec-globaldeclarationinstantiation) and [declarative environment records](https://tc39.es/ecma262/multipage/executable-code-and-execution-contexts.html#sec-declarative-environment-records).
- Bound source size, tokens, syntax depth, total allocation, bindings and evaluation work. Exercise failure recovery and repeat execution in separate environments. Verify exact error categories and source offsets, interruption, stack bounds and teardown under sanitizers before extending to control flow or host objects. Unsupported language features stay explicit in the results.

A local reference check using Node 24.18.0 in a fresh context for each expression confirmed the starting example and several ordering cases. Use these as regression expectations for the standalone evaluator. Node is only a reference for development.

| Source | Expected completion | What it distinguishes |
| --- | --- | --- |
| `1 - 2 - 3;` | −4 | Left associativity |
| `-0;` | Negative zero | Sign preservation |
| `3; let n = 2;` | 3 | Empty declaration completion |
| `let n; n;` | `undefined` | A binding with no initializer |
| `let a = b; let b = 1;` | ReferenceError | An uninitialized binding |
| `const a = 2; a = 3;` | TypeError | Assignment to a constant |
| `const a = 1; a = unknown;` | ReferenceError | Evaluation of the right side precedes the attempted write |
| `unknown; let a; let a;` | SyntaxError | Parse errors precede evaluation |
| `1 + +2;` and `1++2;` | 3 and SyntaxError | Token boundaries |

## M8 — Qualify untrusted browsing

Review the threat model before enabling remote active content. Separate privileged UI and resource access from content processing using the strongest enforceable isolation supported by each target. Validate message sizes and identities. Apply least privilege, process and memory budgets, origin separation, permission mediation and crash recovery. Explicitly restrict a platform to trusted content if it cannot enforce the required boundary.

Add web policy and storage in testable increments, including cross-origin requests, mixed content, content security policy, cookies, cache partitioning, private sessions and data clearing. Keep unsupported permissions denied. Maintain malformed-input and resource-exhaustion regression suites for parsers, decoders and script execution.

**Exit** — document the allowed content profile and complete a security review per target. Verify that a page cannot read another origin's state, arbitrary local files or privileged host resources. A renderer failure leaves the shell usable. Test recovery, clearing state and interruption under load before expanding access.

## M9 — Ship the embeddable library

Version the API, define compatibility and ownership rules, install headers and libraries, publish a minimal consumer and an interactive browser sample, and include dependency notices. Document event-loop integration, offscreen rendering, configuration, navigation policy, teardown and failure recovery. Decide static versus shared packaging per host using real consumers. Browser features such as tabs and bookmarks belong to the shell.

**Exit** — an independent build uses only the installed package and documented headers. Exercise a second view, a rejected navigation, clean shutdown and reinitialization. Publish separate capability and test results for each target. Keep local-only and remote-capable releases distinguishable.

## Platform track

Mac development remains the priority. Start other hosts once the M2 source interface is exercised. Schedule SrvrOS separately after the local viewer has matured and the current platform is ready for integration. A platform can qualify a local-only build before the network and script phases.

| Target | First integration | Required evidence |
| --- | --- | --- |
| macOS | Apple Silicon, CMake, standalone SrvrUI and SDL3 from M1 | Native resize, scrolling, foreground and close, density checks and offscreen comparisons |
| Windows | Same SDL3 application, MSVC, UTF-8 paths at the API boundary and runtime staging | Clean build and launch, non-ASCII paths, wheel and keys, DPI changes, shared fixtures |
| Linux | Same SDL3 application on a native Linux desktop | Native window, input, clipboard when present, scaling and fixtures. Report X11, Wayland and WSLg results separately. |
| SrvrOS | Reinspect the latest desktop runtime, widget pin, SDK, build and app packaging. Link the portable engine and binding to a native host. | Matched build and guest run, local file, resize, scroll, repeated launch and exit, memory measurements and host fixture parity. Track physical hardware separately. |

Before the SrvrOS port, measure current file, clock, networking, certificate, concurrency and isolation support for the features being enabled. Use current project instructions and matched repository checks. Keep the shared engine in this repository. Decide with the then-current application packaging workflow where the thin native launcher belongs.

## Standards and evidence

Use standards to resolve behavior as coverage grows. Keep a feature list tied to executable tests. Record upstream suite revisions, relevant licenses, selected paths, expected failures and skips. Use independent reference pages for visual comparisons where practical. Script-driven tests become meaningful once their required APIs exist.

| Area | Primary references |
| --- | --- |
| Document construction and defaults | [HTML parsing](https://html.spec.whatwg.org/multipage/parsing.html), [DOM](https://dom.spec.whatwg.org/), [HTML rendering](https://html.spec.whatwg.org/multipage/rendering.html) |
| CSS rules and computed values | [Syntax](https://www.w3.org/TR/css-syntax-3/), [Selectors](https://www.w3.org/TR/selectors-4/), [Cascade](https://www.w3.org/TR/css-cascade-5/) |
| Layout | [Display](https://www.w3.org/TR/css-display-3/), [Normal flow](https://www.w3.org/TR/CSS22/visuren.html#normal-flow), [Text](https://www.w3.org/TR/css-text-3/) |
| Navigation and resource policy | [URL](https://url.spec.whatwg.org/), [Fetch](https://fetch.spec.whatwg.org/) |
| Scripting and scheduling | [ECMAScript](https://tc39.es/ecma262/), [HTML web application APIs](https://html.spec.whatwg.org/multipage/webappapis.html) |
| Compatibility | [Web Platform Tests reference tests](https://web-platform-tests.org/writing-tests/reftests.html), [Test262](https://github.com/tc39/test262) |

## M2 verification

The Mac viewer now follows same-document links using clicks or Tab, Shift+Tab and Enter. Handles belong to one document in one view. Reading the destination is a request to the host, which can refuse it without starting a load. The core indexes the clipped fragments from layout, including nested inline text. It resolves percent-encoded IDs, named anchors and top-of-page destinations. Empty inline targets use nonpainting markers.

On macOS arm64 with SrvrUI `7ddcbd3`, Debug and ASan/UBSan passed 10/10. The separate SDL-free Release configuration passed 7/7 and `otool -L build-core/two_views` showed only libSystem. The [two-view consumer](../examples/two_views.c) renders independently scrolled documents at nonzero origins, exercises a rejected navigation, checks padded rows and resizes each surviving view after the other is destroyed. The [native test](../tests/test_links.c) injected pointer and keyboard events into a 320 × 240 Cocoa window at 2×. The second line of a scrolled link and Enter reached the same lighthouse at offset 690. Back to the start returned to zero. Release elsewhere and focus loss canceled presses. Physical input remains untested.

```sh
mkdir -p build/review
./build/test_links examples/harbour.html build/review
./build-core/two_views build/review/two.ppm
./build/srvr-browser examples/harbour.html
```


## M3 verification

Run `./build/srvr-browser --site examples/site index.html` on macOS. The local host serves the selected directory through a descriptor-based reader. Standalone file mode retains its original one-file authority. The portable [site controller](../include/srvr_browser/site.h) issues bounded requests, allows a provider to cancel outstanding work and ignores late or repeated replies. A candidate page replaces the displayed one only after all its resources are resolved. The Mac sample services requests synchronously. The engine uses a fresh layout with final intrinsic dimensions on commit.

The controller retains 64 history entries and accepts up to 64 subresources, 4 MiB per bitmap and 8 MiB of total response data per navigation. Decoded paths and fragments each fit 1,023 bytes. The local resolver implements a subset of the [URL standard](https://url.spec.whatwg.org/). It decodes UTF-8 path components once, ignores queries for local identity and rejects schemes, authorities, invalid escapes, encoded separators and traversal above the root. Site-root URLs begin with a single slash. The Mac provider rejects all descendant symlinks and nonregular files. It assumes the granted directory is trusted and stable during the session. This is not a sandbox for hostile content.

On macOS arm64 with SrvrUI `7ddcbd3`, Debug and ASan/UBSan passed 16/16, and SDL-free Release passed 11/11. Tests cover the in-memory provider with reversed completion order, cancellation, an edited stylesheet on reload, limits, Unicode path decoding, symlink and FIFO refusal, history, clipped images and both orientations of 24-bit BMP. The three-page sample ran from a [preloaded memory provider](../tests/test_site_memory.c) and in native Cocoa windows at 800 × 600, 550 × 380 and 320 × 280 using synthetic pointer and key events. The back/forward and reload checks restored each saved offset. The intentionally missing bitmap logged a diagnostic, displayed its alternative text and left navigation working. Windows, Linux, SrvrOS and physical input remain unverified.

```sh
mkdir -p build/review
./build/test_site_window examples/site build/review
```

## Reading corpus

M4 increment 1 uses three original, linked documents written for this project. They share [reading.css](../examples/almanac/reading.css). Open them with the command below. The second and third commands save full-page PPMs with CPU measurements and native window BMPs respectively.

```sh
./build/srvr-browser --site examples/almanac index.html
mkdir -p build/review
./build-core/test_corpus examples/almanac build/review
./build/test_corpus_window examples/almanac build/review
```

| Document | What it exercises |
| --- | --- |
| [The quiet hour](../examples/almanac/index.html) | A centered 620px maximum column, article sections, nested lists with omitted end tags, a quotation and a fragment destination |
| [Observation key](../examples/almanac/key.html) | A preserved blank line, indented text, definition lists with optional ends and a link back to the article section |
| [Station guide](../examples/almanac/stations.html) | Two bordered sections stacked at 94% width below 600 CSS pixels and in an equal-width flex row above that breakpoint, including 600px |

The parser follows a subset of [HTML grouping](https://html.spec.whatwg.org/multipage/grouping-content.html) and [tree construction](https://html.spec.whatwg.org/multipage/parsing.html) for paragraphs, headings, lists and sections. A leading line feed immediately following a `pre` start tag is removed. Block defaults cover the article structure, heading levels, lists, descriptions and preformatted text. The first two heading levels use the 20px atlas. Lower levels normally use the inherited 16px body face.

A trailing slash on an ordinary non-void HTML start tag leaves it open. In `<div id=a/>` the slash belongs to the unquoted ID. In `<div id="a"/>` the ID is `a` and the self-closing flag is ignored. Void elements still take no children. The experimental script loader continues to reject self-closing script tags.

The [hidden state](https://html.spec.whatwg.org/multipage/rendering.html#hidden-elements) supplies a default `display:none`, including for `hidden="false"`. The element remains in the document tree. An author display rule can make it visible again. The subset treats `until-found` as hidden without reserving space or revealing it during Find.

The [selector](https://www.w3.org/TR/selectors-4/#combinators) subset adds groups, universal and compound selectors, child, descendant and [sibling combinators](#sibling-selectors-and-container-classes). Limits are 32 selectors in a list, 32 compounds per selector and 64 terms per selector, including [attribute](#attribute-selectors-and-dom-reads), [structural](#structural-selectors) and [logical](#logical-and-link-selectors) conditions and nested branches. An invalid selector discards the group except inside forgiving lists. Exceeding a complexity limit fails the candidate load. The [box model](https://www.w3.org/TR/css-box-3/) and [sizing](https://www.w3.org/TR/css-sizing-3/#box-sizing) subset adds widths, minimum widths and maximum widths up to 32,767px or 1,000%, auto width, content-box and border-box sizing, [signed margins](#signed-margins-and-overflow), [percentage margins](#percentage-margins-and-gaps), font-relative dimensions and margins, auto margins, unitless zero and a [uniform border](#borders-and-background-clipping). Vertical margins add without collapsing. [Padding](#relative-lengths-and-background-colors) can differ by side. Border thickness is uniform. Preformatted lines preserve spaces and line breaks using the proportional atlas. Oversized lines clip. The [four whitespace modes](#whitespace-and-character-widths) inherit.

The [offscreen test](../tests/test_corpus.c) checks every text run against its horizontal clip, verifies link hits and border pixels and returns to the original geometry after a 320 → 550 → 800 → 320 cycle without reparsing. Its wide-column check caught the rejection of unitless zero in `margin: 0 auto`. The [Cocoa test](../tests/test_corpus_window.c) follows a link after scrolling, returns to a fragment on another page, and checks Home, End and Page Down with synthetic SDL events.

### First reading baseline

On macOS arm64 using SrvrUI `7ddcbd3`, Debug and ASan/UBSan passed 18/18 each and SDL-free Release passed 12/12. Native windows at 800 × 600, 320 × 360 and 550 × 490 used 2× backing. The three-page image sample still passed, including its intentional missing bitmap.

The CPU figures are one local run of the Release browser with the standalone SDL-free toolkit built with default CMake flags. Each mean spans 200 reflows alternating between 320 and 800 logical pixels or 200 repaints at 800 × 600, 1×. Peak bytes count the view and its arena allocations during load and resize, including overlapping old and new layouts. This excludes host buffers, site state, process overhead and the output canvas. These numbers are baselines for comparison on this machine.

| Document | Height at 320 / 550 / 800 px | Reflow | Repaint | Peak view bytes |
| --- | --- | --- | --- | --- |
| Article | 957 / 737 / 693 | 38.8 µs | 1.82 ms | 189,232 |
| Reference | 769 / 637 / 637 | 18.1 µs | 1.66 ms | 111,240 |
| Stations | 707 / 597 / 575 | 19.2 µs | 1.57 ms | 111,240 |

### Selection and find

The [portable view](../include/srvr_browser/view.h) exposes text, selection, hit testing and forward or reverse literal search. Each layout produces UTF-8 text and maps painted runs to byte offsets. Selection endpoints use [grapheme boundaries](#portable-grapheme-boundaries). They may run in either direction and survive relayout with identical text when the selected source stays visible. A successful document replacement clears them. A failed load preserves the current selection. Treat the text and selection slice as borrowed until the next reflow or load.

The model draws on the [Selection API](https://www.w3.org/TR/selection-api/) and [rendered text collection](https://html.spec.whatwg.org/multipage/dom.html#the-innertext-idl-attribute). It uses one newline between text blocks, keeps forced breaks, normalizes ordinary spaces and omits generated list markers and loaded images. Alternative text appears for missing images. A preformatted tab expands to eight spaces. A soft wrap leaves the underlying phrase intact. DOM ranges and full Unicode case folding remain open. The default search folds ASCII letters. The exact-case option compares UTF-8 bytes.

The host handles the clipboard and uses SrvrUI’s search bar for composition, editing, navigation and case matching. Dragging a link selects its text without following it. Closing Find keeps the highlighted selection for copying. The search field holds up to 255 UTF-8 bytes.

```sh
./build/test_reading_window examples/almanac build/review
```

On macOS arm64, Debug and ASan/UBSan passed 21/21 each. SDL-free Release passed 14/14. The [selection tests](../tests/test_selection.c) cover code point boundaries, clipped caret hits, failed replacement, search direction and wraparound. [Raster tests](../tests/test_highlight.c) compare reversed and forward ranges, clipped tiles, links and partial words at 1× and 2×. The [native window test](../tests/test_reading_window.c) used synthetic input on Cocoa, selected a scrolled link without navigating, resized between 320 and 800 pixels, navigated results in both directions, toggled case sensitivity and dismissed the search bar. Clipboard round-trip was checked only on SDL’s dummy driver to preserve the Mac clipboard. Manual input and native clipboard transfer remain unverified.

At all three corpus widths the selected phrases, including a cross-link phrase and a preformatted blank line, stayed unchanged. Page heights matched the first baseline. With the same measurement method, mean reflows were 45.5 / 20.2 / 21.8 µs, repaints 1.82 / 1.68 / 1.57 ms and peak view sizes 211,840 / 117,416 / 117,416 bytes for the article, reference and stations respectively. The logical text buffer and command offsets add memory and reflow work.

### Zoom and type sizes

The [observatory article](../examples/observatory.html) uses absolute sizes, relative headings and an inset note. Run it in the Mac viewer, then try Command+Plus, Command+Minus and Command+0. The viewer offers steps from 50% to 300%. The public `sb_view_set_zoom` API accepts any integer percentage in that range, including before the first load. A failure preserves the current page, selection, focus and geometry.

[Page zoom](https://www.w3.org/TR/cssom-view-1/) changes how much content fits on a line. Canvas density independently controls how many physical pixels back each logical pixel. A zoom change rescales absolute dimensions, borders, margins, list indentation, images and type. Percentage widths still resolve against the available width. The view keeps its zoom during navigation. Width and zoom changes use a text offset and its distance from the top line to restore the reading position where possible. Long stretches without text fall back to the relative position in the document. A host clamps the result to the visible viewport.

The [font-size](https://www.w3.org/TR/css-fonts-4/#font-size-prop) subset accepts [absolute lengths](#absolute-css-lengths) from 8 through 96 CSS pixels. Percentages and [em and rem units](https://www.w3.org/TR/css-values-4/#font-relative-lengths) keep up to two fractional digits. Relative sizes round to integer CSS pixels and clamp to the same bounds. The root starts at 16px. Embedders supplying custom measurement must now handle effective sizes from 4 to 288 logical pixels. The SrvrUI binding calls the original atlas paths at 16 and 20, and filters glyph coverage from the bundled raster at other sizes. Enlarged text can appear softer. Bitmaps use nearest-neighbor scaling.

```sh
mkdir -p build/review
./build/test_zoom_window examples/observatory.html examples/almanac build/review
./build/srvr-browser examples/observatory.html
```

On macOS arm64, Debug and ASan/UBSan passed 24/24 each. SDL-free Release passed 16/16 and the two-view executable linked only libSystem. The [core zoom test](../tests/test_zoom.c) covers rejected changes and a failed reflow, focus, selection, restored line offsets and independent views. The [atlas tests](../tests/test_atlas.c) compare native-size pixels directly with SrvrUI, check fallback and tiled clips at both densities, and sample scaled images. The [history test](../tests/test_site.c) restores a reading line across a zoom and width change.

The [window test](../tests/test_zoom_window.c) exercised Cocoa at 2× backing with synthetic events. At 800px wide, the observatory article grew from 705px to 895px tall at 125% and returned to 705px after reset without reparsing. At 320px and 150%, the active Find result stayed in view. The site retained 125% zoom through a link and Back. The reading corpus retained the original page heights at 100%. Physical input and other platforms remain unverified.

### Multilingual text

Open [One moon, many names](../examples/languages.html) to compare Greek, Arabic, Hindi and Japanese with the atlas headings. These commands launch the viewer and save the Cocoa test captures.

```sh
./build/srvr-browser examples/languages.html
mkdir -p build/review
./build/test_languages_window examples/languages.html build/review
```

The [Mac binding](../include/srvr_browser/coretext.h) keeps covered runs on the SrvrUI atlas. Its [Core Text renderer](../src/srvrui/coretext.c) shapes other runs up to 65,536 UTF-8 bytes and draws in tiles up to 256 × 256 physical pixels. The [portable binding](../include/srvr_browser/srvrui.h) keeps the original replacement glyph behavior. Font availability and the resulting fallback metrics can vary between Macs.

The portable line breaker supports opportunities around Han and kana, with a subset of [Unicode line breaking](https://www.unicode.org/reports/tr14/) for punctuation, combining marks and joiners. The [mark ranges](../src/layout/combining.inc) include generation instructions for Unicode 16.0.0 and are covered by the [Unicode license](../third_party/UNICODE-LICENSE.txt). On the Mac path, [composed character boundaries](../src/srvrui/composed.c) constrain page selection, hits and search endpoints. The [integration test](../tests/test_international.c) checks a decomposed accent, a joined astronaut emoji, an Arabic word with reversed caret positions and Japanese reflow. These examples cover part of [Unicode segmentation](https://www.unicode.org/reports/tr29/).

The [window test](../tests/test_languages_window.c) opens at 800 × 600 and narrows to 320 × 420. It composes Japanese in Find, commits a query, checks the selected phrase across a soft wrap, positions the query caret by pointer and follows the Japanese fragment link. Reviewing the captures exposed replacement glyphs in Find and thin gaps between adjacent highlights. The viewer now uses native glyphs and pointer metrics for those queries and fills the full rounded advance when a run is selected. SrvrUI still owns editing and keyboard movement.

Layout still places successive words left to right. Multiword bidirectional ordering, shaping across style boundaries, full Unicode line breaking, normalization and Unicode case folding remain open. The SrvrUI search field still moves its caret by code point. Physical input methods and the system clipboard were not exercised in the native tests.

#### Multilingual verification

On macOS arm64 Debug and ASan/UBSan passed 27/27 each. In the Cocoa run with synthetic SDL events, page height grew from 624 to 709 logical pixels and Find scrolled to offset 369. A regression check caught missing marked text feedback in the composition overlay. It now checks for both selection pixels and a visible underline within the field. The reviewed captures show the marked character before commit and the full query afterward.

The [raster tests](../tests/test_coretext.c) compare full and tiled rendering at 1× and 2×, including color emoji and stride guards. SDL-free Release passed 16/16 with the atlas and 18/18 with the system adapter. The two-view atlas executable linked only libSystem in both builds. The atlas-only Release viewer passed 24/24. The three almanac pages retained their earlier heights across 320, 550 and 800 pixels. Portable Release mean reflows were 49.3 / 23.6 / 24.2 µs, repaints 1.82 / 1.68 / 1.57 ms and peak view sizes 211,880 / 117,456 / 117,456 bytes in article, reference and stations order. These timings measure the portable corpus only.

### Responsive images and clipping

[Framing the hills](../examples/site/framing.html) reuses the field journal’s 216 × 88 bitmap four ways. Launch it in site mode so the host can supply the bitmap. The two tests exercise the same document through the portable library and the viewer.

```sh
./build/srvr-browser --site examples/site framing.html
./build-core/test_framing examples/site --benchmark
mkdir -p build/review
./build/test_framing_window examples/site build/review
```

| Feature | Implemented subset |
| --- | --- |
| Image dimensions | Trimmed unsigned integer `width` and `height` attributes from 0 through 32,767. CSS overrides the hints, including explicit `auto`. Missing images still use their alternative text. |
| Replaced elements | [Intrinsic proportions](https://www.w3.org/TR/CSS22/visudet.html#inline-replaced-width), pixel and percentage dimensions, minimum and maximum sizes, box sizing, margins, borders and padding for loaded block and inline images. A cap on an automatic dimension keeps the other explicit size intact. |
| Fitting | [Object fit](https://www.w3.org/TR/css-images-3/#the-object-fit) supports `fill` (default), `contain`, `cover`, [`none` and `scale-down`](../tests/test_object_fit_extra.c) with nearest-neighbor sampling. The background shows through unused space. |
| Blocks | `height`, `min-height` and `max-height` accept nonnegative absolute lengths, `em`, `rem`, [percentages](#percentage-heights) or unitless zero. The first two default to `auto` and the last to `none`. Both [overflow](https://www.w3.org/TR/css-overflow-3/#overflow-properties) values `clip` and `hidden` clip children at the padding edge. See [signed margins and overflow](#signed-margins-and-overflow) for visible overflow and the remaining defaults. |

The [geometry test](../tests/test_framing.c) checks the image positions, the background around the fitted print, crop pixels, a link that ends exactly at the clipping boundary and a selected caption below it. The [raster checks](../tests/test_image.c) distinguish centered cropping from stretching using an asymmetric 4 × 2 source. They compare full and tiled output, focus outlines and untouched stride padding at 1× and 2×. The [interaction checks](../tests/test_interaction.c) follow a link from fully clipped to visible and back as the box changes size. Fully clipped runs remain in logical text and Select All. [CSS visibility](#css-visibility) can exclude text from both. Find skips fully clipped runs, including matches that would cross them. A partially visible run remains searchable in full.

Independent overflow axes and nested scrolling remain open. In particular, `hidden` has no programmatic scrolling yet. The viewer still decodes a separate bitmap per image use.

#### Image and clipping verification

On macOS arm64 Debug and ASan/UBSan passed 29/29 each. SDL-free Release passed 17/17 with the atlas and 19/19 with the system adapter. The atlas-only Release viewer passed 26/26. The first sanitizer run found a lifetime error in the selection test. Its fake view still pointed at an array after leaving the test block. Restoring the original command array before leaving the block fixed it. The isolated selection check with stack-use-after-return detection and the five full configurations passed afterward.

The [native test](../tests/test_framing_window.c) used synthetic SDL input on a 2× Cocoa window. At 800 × 600 and 320 × 420, the proportional print measured 540 × 220 and 284 × 116 respectively. The dark mat changed from side bands to top and bottom bands. Clicking the full print jumped to the crop at offset 627 in the narrow window. The final strip accepted a click inside its 56-pixel opening, ignored a click just below it and returned to the top section. At 125% zoom the 160px frames measured 200 logical pixels tall. Back from the journal restored the framing page's scroll offset. The [memory provider](../tests/test_site_memory.c) also visited all four pages. The intentional missing image on Light Study still exercised alternative text and warning recovery.

The [same CPU benchmark](../tests/reading_benchmark.h) ran on the SDL-free Release build with the portable atlas. The almanac pages kept their earlier heights at 320, 550 and 800 pixels. The extra image and sizing fields increased each almanac view's peak by 2,304 bytes compared with the preceding run.

| Page | Mean reflow | Mean repaint | Peak view allocation |
| --- | ---: | ---: | ---: |
| The quiet hour | 48.0 µs | 1.83 ms | 214,184 bytes |
| Observation key | 23.0 µs | 1.67 ms | 119,760 bytes |
| Station guide | 22.9 µs | 1.56 ms | 119,760 bytes |
| Framing the hills | 29.3 µs | 2.07 ms | 464,016 bytes |

### Positioning and stacking

[West Ridge](../examples/site/ridge.html) puts three positioned boxes over a linked landscape. The **Route** link appears first in the markup. Its higher stacking level places it over the dark caption and the picture. Clicking the caption text leaves the page unchanged. Clicking an uncovered part of the picture opens the framing study. Tab reaches Route before the image. Selecting and searching still follow source order.

```sh
./build/srvr-browser --site examples/site ridge.html
mkdir -p build/review
./build/test_ridge_window examples/site build/review
```

- [Positioning](https://www.w3.org/TR/css-position-3/) supports static flow, relative block displacement and absolute blocks. Absolute links become blocks. Each inset takes `auto`, unitless zero, signed absolute lengths from −32,767px through 32,767px or signed `em` and `rem` lengths. [Signed percentages and the `inset` shorthand](#percentage-insets) work on both axes. Ordinary absolute blocks with automatic width or height [stretch between opposing insets](#opposing-insets-and-automatic-height). Top and left win when fixed sizes, margins and offsets overconstrain the box. Auto-width images keep their intrinsic sizing. Width percentages resolve against the enclosing block's padding box.
- [Stacking contexts](#stacking-contexts) group positioned descendants at the nearest numeric stacking level or the root. After the context background and border, negative levels paint first, followed by normal content, then zero and positive levels. Equal levels follow the painting sequence, including [flex and grid item order](#item-order-and-painting). Point queries respect this order and ancestor clips.
- The centered cover crop cut off the sun at 320 pixels and lost it entirely at 125% zoom. [Object positioning](https://www.w3.org/TR/css-images-3/#the-object-position) accepts [physical keywords](../tests/test_object_position_keywords.c), [signed percentages](../tests/test_object_position_fraction.c) through ±1,000%, [lengths](../tests/test_object_position_length.c) through ±32,767px and four-part edge offsets. The two axes retain hundredth-percent or hundredth-pixel precision. [Variable substitution](../tests/test_css_var_object.c) applies to both the position and the fit. The page uses `78% 50%`. Its window test checks for the orange sun clear of both horizontal edges. The [pixel tests](../tests/test_image.c) cover both ends of each axis, centering and fractional pixel boundaries.

The immediate block still supplies the positioning rectangle. The engine does not yet walk past static ancestors to a more distant containing block. Ancestor clips still apply. Relative inlines, fixed and sticky positioning and complex shrink-to-fit widths remain open. Keyboard focus and Find account for clipping but do not subtract areas hidden by overlapping foreground objects.

#### Positioning verification

On macOS arm64 Debug and ASan/UBSan passed 32/32 each. SDL-free Release passed 19/19 with the atlas and 21/21 with the system adapter. The atlas-only Release viewer passed 29/29. The [stacking tests](../tests/test_stacking.c) check nested range ordering, source-order ties, balanced clips, malformed ranges and allocation failures. The [offscreen test](../tests/test_position.c) compares tiled and full pixels at both densities, verifies hits through overlapping backgrounds, follows source-order focus and selection, and preserves the active page on a failed reflow.

The [native test](../tests/test_ridge_window.c) exercised an 800 × 600 window, a 320 × 450 window, 125% zoom and Back navigation with synthetic SDL input. The route opened at offset 424 in the narrow view. Both Tab then Enter on the picture and a pointer click on its uncovered area opened the framing study. The portable [site test](../tests/test_site_memory.c) found the three overlapping labels in document order. The [responsive corpus](../tests/test_framing.c) measured 103 pixels of clearance between the caption and Route at 320 pixels wide and 46 pixels at 125% zoom.

| Portable Release page | Mean reflow | Mean repaint | Peak view allocation |
| --- | ---: | ---: | ---: |
| The quiet hour | 48.4 µs | 1.82 ms | 217,272 bytes |
| Observation key | 22.3 µs | 1.67 ms | 122,848 bytes |
| Station guide | 23.2 µs | 1.57 ms | 122,848 bytes |
| Framing the hills | 30.8 µs | 2.11 ms | 471,200 bytes |
| West Ridge | 46.8 µs | 2.85 ms | 333,336 bytes |

### Cascade layers

[Author cascade layers](../tests/test_css_layers.c) retain their first declared order across stylesheets. Named layers can reopen, including by a dotted path. Anonymous blocks each establish a new layer. Normal unlayered rules take precedence over layered ones. Within a layer, direct rules similarly outrank sublayers. Important declarations reverse the layer order. Inline declarations retain precedence at equal importance. Custom properties use the same ranking.

Fifty cases agreed with Chrome, including nested order, anonymous layers, escaped names and reopening. Native tests adapt four layer controls from the pinned Web Platform Tests. They check paint, links and restyling across a media boundary. The parser also recognizes escapes in the names of `@media`, `@supports` and `@layer`. Sixty escaped keyword controls matched Chrome. The registry allows 64 layer nodes and 16 levels. Layered imports remain open.

[Rollback](../tests/test_css_revert_layer.c) handles `revert-layer` and `revert` for supported properties, including custom properties, shorthands and `all`. The engine retains lower-priority declarations when rollback can occur. A change to a custom property can change which declaration wins after substitution. A caller's style budget limits this work. Without one, the engine caps repeated scans at 4,194,304 work units per restyle.

Eleven [pinned cascade tests](../third_party/wpt/css/css-cascade/) match their full reference at both densities. Native tests also check selected assertions from two script-driven pages. Two priority models checked against Chrome produced 4,802 matching cases across ordinary and custom properties. Two separate controls differ from Chrome. Here `text-align` resets `text-align-last`, and an invalid `all:var(--missing,red)` unsets each affected property. Chrome retained the last-line alignment and applied red to the text in those controls. The parser also recognizes escaped spellings when the entire identifier decodes to a rollback keyword. Thirteen Chrome controls cover direct declarations, inline importance, variable fallbacks, quoted values and longer names.

### Width media queries

At 320 logical pixels wide, **Route** used to overlap the caption by 7 pixels at 150% zoom and 60 at 175%. [West Ridge](../examples/site/ridge.html) now moves the link above the caption and hides the plate number at or below 240 CSS pixels. A second rule at 160 CSS pixels adjusts the type and padding and shifts the crop to keep the sun in frame at 300%.

```sh
./build/srvr-browser --site examples/site ridge.html
mkdir -p build/review
./build/test_ridge_window examples/site build/review
./build/test_framing examples/site --sweep
```

The [media query parser](../src/css/css.c) accepts `width`, `min-width` and `max-width` with signed [absolute lengths](#absolute-css-lengths) and unitless zero. [Range comparisons](../tests/test_media_range.c) support either operand order, chained bounds like `(400px <= width < 600px)` and the boolean feature `(width)`. All 47 expressions agreed with Chrome at 400, 500 and 600 CSS pixels. The live test also checks paint and link changes at both boundaries. The parser supports `screen`, `all`, comma-separated alternatives and up to 16 nested groups. Each [conditional group](https://www.w3.org/TR/css-conditional-3/#at-media) keeps its original position in the cascade. Inactive rules count toward the stylesheet rule budget. Unsupported alternatives do not match. Height, orientation, preferences, other relative units and HTML `media` attributes remain outside this subset.

[Logical conditions](../tests/test_media_logic.c) support grouping, `and`, `or`, `not` and the media-type modifiers `only` and `not`. Negating an unknown feature leaves it unknown. A true alternative can still match, as in the [pinned invalid range test](../third_party/wpt/css/mediaqueries/mq-range-001.html). That reference pair matched at both densities. Changing its valid alternative to `width < 0px` in a temporary copy caused 50,000 pixel differences. Additional checks of 824 expressions at three widths agreed with Chrome.

[CSS feature queries](../tests/test_supports.c) evaluate a single declaration with the regular property parser, combine terms with grouped `not`, `and` and `or`, and nest with media rules. Conditions are bounded to 16 levels. Until nested scrolling works, `overflow:auto` and `overflow:scroll` return false even though both values can clip content. Unimplemented query functions also return false. Across 83 declarations, Chrome accepted 17 more than this engine. All declarations accepted here were also accepted by Chrome.

Eight [pinned conditional tests](../third_party/wpt/css/css-conditional/at-supports-001.html) share a [green square reference](../third_party/wpt/css/css-conditional/at-supports-001-ref.html). Before feature queries, all eight failed with 375,000 differing pixels at the two densities combined. All eight now match, including cascade order, mixed nesting, important declarations and invalid semicolons.

The [selector query](../tests/test_supports.c) accepts one complex selector. It checks each nested branch in `:is()` and `:where()` even though ordinary matching can ignore an invalid branch. Unimplemented pseudo-elements remain unsupported. Four [selector reftests](../third_party/wpt/css/css-conditional/at-supports-selector-001.html) match at both densities. Two were passing negative controls. The two newly passing tests, including [nested logical combinations](../third_party/wpt/css/css-conditional/at-supports-selector-detecting-invalid-in-logical-combinations.html), removed 250,000 pixel differences.

[Media em and rem units](../tests/test_media_font_units.c) use the initial 16px font size even when the root font changes. The parser retains up to six fractional places. All 156 checks of 26 queries, three widths and two root settings agreed with Chrome. Very close boundaries can still differ. At 500px Chrome matched `(width <= 31.2499em)` while the exact comparison here rejected it.

Compare `logical_width × 100` with `query_px × zoom_percent` using 64-bit integers. This preserves [fractional viewport widths](https://www.w3.org/TR/mediaqueries-4/#width) and inclusive limits. For example, 360 logical pixels at 150% matches `(max-width: 240px)`, while 361 does not. Before initial layout the view defers viewport-dependent groups. Documents without media rules keep their existing styles during reflow.

When earlier text disappeared, restoring a global byte offset could scroll to the wrong paragraph. [Scrolling](../src/core/selection.c) on responsive pages now tracks the source node and a byte offset from its first run. A disappearing anchor falls back to the page height fraction. The public `sb_scroll_position` structure grew by two fields. Rebuild embedders against the new header. Selection clears if the logical text changes or a selected source becomes hidden, even if another element displays identical text. An open Find bar retries the query if the result disappears or a previous miss might now match.

#### Media query verification

The [CSS tests](../tests/test_css.c) check fractional widths, nested groups, malformed conditions and resource limits. [Reflow tests](../tests/test_media.c) force failures during both cascade and layout and verify the prior styles, geometry, zoom, focus, selection, counters and memory usage. [Linked stylesheet tests](../tests/test_media_site.c) complete requests in reverse order and sample rendered pixels before and after navigation. [Scroll tests](../tests/test_zoom.c) cover both breakpoint directions, a wrapped paragraph and a disappearing source.

On macOS arm64, Debug and ASan/UBSan passed 34/34 each. SDL-free Release passed 21/21 with the atlas and 23/23 with the system adapter. The atlas-only Release viewer passed 31/31. The [width sweep](../tests/test_framing.c) checked every integer width from 320 through 800 at all 13 viewer zoom levels, or 6,253 combinations. Portable Release and ASan/UBSan produced identical results. No text run extended beyond the viewport horizontally, no run was fully clipped, and the smallest measured separation between the caption text and the button was 32 logical pixels. At 320 pixels wide, the new vertical gaps were 35 pixels at 150% and 39 at 175%. All changes used a single HTML parse.

The [Cocoa window test](../tests/test_ridge_window.c) used synthetic SDL input. An open Find bar switched between a match for “PLATE” and a miss when the label disappeared and returned. Clicking **Route** at 175% opened the guide, and Back restored the top. At 300% the original crop cut off the right side of the sun. The tighter layout now uses 81% horizontal alignment. Window captures and pixel checks verified the revised crop at 200% and 300% along with the larger layouts. Physical input and other operating systems remain unverified.

| Portable Release page | Mean reflow | Mean repaint | Peak view allocation |
| --- | ---: | ---: | ---: |
| The quiet hour | 50.0 µs | 1.83 ms | 217,280 bytes |
| Observation key | 23.7 µs | 1.65 ms | 122,856 bytes |
| Station guide | 24.6 µs | 1.57 ms | 122,856 bytes |
| Framing the hills | 31.5 µs | 2.11 ms | 471,208 bytes |
| West Ridge | 93.7 µs | 2.87 ms | 353,456 bytes |

West Ridge now pays for another cascade and temporary node storage on width or zoom changes. Its mean reflow rose from 46.8 µs to 93.7 µs in the 200-iteration width cycle. The page also contains additional CSS, and the allocation peak includes the expanded zoom tests. This comparison does not isolate the cost of any single change.

### Flex rows

Open [Station guide](../examples/almanac/stations.html) at 800 × 600 to compare the stops side by side. Select from **Draw the ridge** to **Orchard gate** in the next column. Shrink the window below 600 CSS pixels or zoom from 125% to 150%. The same selection now spans stacked sections. Reset zoom and use Tab to visit the links in reading order.

```sh
./build/srvr-browser --site examples/almanac stations.html
mkdir -p build/review
./build/test_corpus_window examples/almanac build/review
./build/test_corpus examples/almanac build/review
```

The [Flexbox](https://www.w3.org/TR/css-flexbox-1/#flex-property) subset supports [horizontal rows](#flex-flow-and-content-alignment) and [vertical columns](#flex-columns) with [row and column gaps](#percentage-margins-and-gaps) and static or relatively positioned element children. Nested rows use the same algorithm. Each line resolves [flexible lengths](#flexible-lengths) after accounting for gaps, margins and edges. Cumulative rounding keeps the final edge aligned.

| Item declaration | Width behavior |
| --- | --- |
| `flex: 1` through `flex: 32767` | Grow proportionally from a zero percent basis, subject to the item’s minimum and maximum. |
| `flex: 1 0 auto` and other supported positive integer weights | Grow from the specified width or the measured width of plain text. An empty item without a width starts at zero. Preserve the base when space runs out. |
| No declaration or `flex: initial` | Start at the automatic basis, use a shrink factor of one and leave any surplus to other items or alignment. |
| `flex: auto` | Both factors are one. Start at the automatic basis. |
| `flex: none` | Reserve the declared width or measure simple text, subject to box sizing and minimum and maximum widths. |

The tallest item sets the natural row height. A specified height, minimum and maximum constrain the container. By default, shorter auto-height items stretch their backgrounds, borders and clips unless a maximum height or positioned descendant prevents it. [Item alignment](#item-alignment) and vertical auto margins can override stretching. The layout can clip overflowing content. [Horizontal distribution](#horizontal-content-distribution) supports positive free space.

List containers, direct images, line breaks, direct form controls, direct non-whitespace text and items requiring complex intrinsic width measurement fall back to ordinary flow. Visible direct element children retain block display. Unsupported declarations are ignored. The [CSS tests](../tests/test_css.c) check cascade, invalid forms, blockification and transitions across media conditions.

The shorter page exposed a white band below its final block. The painter now uses the [root or body background](https://www.w3.org/TR/css-backgrounds-3/#special-backgrounds) for the full canvas. [Page tests](../tests/test_page.c) check the default white surface, hidden sources, competing root and body colors, scroll and conditional color changes. CSS also accepts the 16 basic [named colors](https://www.w3.org/TR/css-color-4/#named-colors), orange, gold, pink and lightblue for text, solid backgrounds and borders. A single solid color is valid for `background`.

### Structural selectors

The [CSS matcher](../src/css/css.c) handles `:root`, `:empty`, and the first, last, only, nth and nth-last forms of both [child and type selectors](https://www.w3.org/TR/selectors-4/#structural-pseudos). Each adds class specificity. Hidden siblings count. Text siblings do not. Whitespace text prevents an `:empty` match. The document root occupies position one in both directions.

The [An+B parser](../src/css/positions.c) accepts `odd`, `even`, signed integers and forms such as `-2n + 7`. Coefficient and offset magnitudes are bounded by `INT_MAX`. The [tests](../tests/test_positions.c) compare signed cases against direct enumeration, check mixed sibling types and interrupt preprocessing at every charged step in a sample tree. Both child directions support the [optional selector filter](#relational-selectors-and-filtered-positions). Escaped identifiers remain unsupported.

### Plaintext and optional breaks

[HTML plaintext](https://html.spec.whatwg.org/multipage/parsing.html#plaintext-state) consumes the rest of the input literally, including apparent closing tags and character references. Its default block and preformatted styles can be overridden. The [HTML tests](../tests/test_html.c) compare layout with escaped preformatted markup. The experimental script loader still rejects that context.

[Inline `wbr`](https://html.spec.whatwg.org/multipage/text-level-semantics.html#the-wbr-element) permits a break without adding a space or a selectable character. Hidden and preformatted cases keep the run together. [Paint tests](../tests/test_wrap_paint.c) compare selected and unselected links at narrow and wide widths. An optional hyphen at U+00AD remains separate work because the renderer currently maps painted bytes directly to selection offsets.

### Pinned reftest baseline

[Web Platform Tests revision 146d8da](https://github.com/web-platform-tests/wpt/tree/146d8da75992b51c71af28aedcd679e6bb26761c) supplies 330 unmodified static pairs in [third_party/wpt](../third_party/wpt), with the [upstream license](../third_party/wpt/LICENSE.md). Each downloaded file matched its upstream Git blob ID. The local [runner](../tests/test_wpt_baseline.c) loads the selected files offline, renders each supported pair into separate atlas canvases at both 1× and 2× and compares every physical pixel. Each canvas is 800 CSS pixels wide and at least 600 CSS pixels tall. Both canvases expand to fit the taller document up to a 4,096px limit. The runner checks colored rectangles, gradient samples, bordered text rows and continuous text decoration strokes so a blank match cannot pass. This is a small local [reftest](https://web-platform-tests.org/writing-tests/reftests.html) comparison. It does not run the upstream browser harness or establish general compatibility.

```sh
./build/test_wpt_baseline third_party/wpt
ctest --test-dir build -R wpt_baseline -V
```

The standalone run returns failure on any pixel mismatch. CTest checks for changes to the recorded outcomes. The current subset has **330 passes, 0 failures and 0 skips**.

| Test | Result | Observation |
| --- | --- | --- |
| [Repeating implicit tracks](../third_party/wpt/css/css-grid/implicit-grids/grid-support-grid-auto-columns-rows-002.html) | Pass | Six colored rectangles, including a two-column span and a three-row span, match an absolutely positioned reference. |
| [Negative grid item margin](../third_party/wpt/css/css-grid/grid-items/grid-items-contribution-negative-margins.html) | Pass | The first item contributes zero width. The second covers the entire 100px green square. |
| [Absolute percentage size](../third_party/wpt/css/CSS2/positioning/abspos-width-004.xht) | Pass | A child fills the entire padding box, covering the red area inside a green border. |
| [Zero](../third_party/wpt/css/CSS2/normal-flow/height-090.xht), [negative zero](../third_party/wpt/css/CSS2/normal-flow/height-092.xht), [positive zero](../third_party/wpt/css/CSS2/normal-flow/height-093.xht) and [zero maximum](../third_party/wpt/css/CSS2/normal-flow/max-height-090.xht) | 4 passes | Text remains visible outside the zero-height box with no red background. |
| [Left](../third_party/wpt/css/CSS2/positioning/left-offset-percentage-002.xht) and [top](../third_party/wpt/css/CSS2/positioning/top-offset-percentage-002.xht) percentage inheritance | 2 passes | The child resolves the inherited percentage against a zero-sized box, leaving the green square over the red one. |
| [Stacking levels 001](../third_party/wpt/css/CSS2/zindex/z-index-001.xht) through [014](../third_party/wpt/css/CSS2/zindex/z-index-014.xht) | 14 passes | Two overlapping squares test integer limits, signed zero, positive and negative values, automatic levels and inheritance. Only the green square and caption should remain visible. |
| [Auto margins after size constraints](../third_party/wpt/css/CSS2/positioning/absolute-non-replaced-width-027.xht) | Pass | A centered 34px square covers the 33px red box, matching a 100px green square and its caption. |
| [Absolutely positioned flex child](../third_party/wpt/css/css-flexbox/flexbox_order-abspos-space-around.html) | Pass | Three 80px yellow items begin at 33px, 177px and 321px. The empty positioned sibling takes no space. The reference check requires all three text runs, the gutters and both side borders. |
| [Lowercase q](../third_party/wpt/css/css-values/q-unit-case-insensitivity-001.html) and [uppercase Q](../third_party/wpt/css/css-values/q-unit-case-insensitivity-002.html) | 2 passes | Each 105.83333Q square must cover the red square beneath it and match a 100px green square. |
| [Visible descendant](../third_party/wpt/css/CSS2/visufx/visibility-descendants-002.html) | Pass | The hidden line reserves space above the green text. A blue border encloses both lines and no red ink appears. |
| [currentcolor-001](../third_party/wpt/css/css-color/currentcolor-001.html) and [currentcolor-002](../third_party/wpt/css/css-color/currentcolor-002.html) | 2 passes | Direct and inherited `currentColor` produce a solid green 192 × 192 square with no visible red or contrasting text. |
| [hex-001 through hex-004](../third_party/wpt/css/css-color/hex-003.html) | 4 passes | Each pair of 12em × 6em blocks fills the expected 192 × 192 square. The short forms use #007700 and the long forms use #008000. |
| [rgb-001 through rgb-008](../third_party/wpt/css/css-color/rgb-001.html) | 8 passes | Both comma and space syntax replace a red fallback. Each full frame matches the [green square](../third_party/wpt/css/css-color/greensquare-ref.html). |
| [rgba-001 through rgba-008](../third_party/wpt/css/css-color/rgba-001.html) | 8 passes | Numeric and percentage channels with omitted or fully opaque alpha. Fractional transparency is tested separately in [alpha paint](../tests/test_alpha_paint.c). |
| [hsl-001 through hsl-008](../third_party/wpt/css/css-color/hsl-001.html) and [hsla-001 through hsla-008](../third_party/wpt/css/css-color/hsla-008.html) | 16 passes | Angle and number hues, both separators and opaque alpha replace red with green. |
| [background-color-hsl-001 through 004](../third_party/wpt/css/css-color/background-color-hsl-003.html) | 4 passes | Translucent rows, comments, scientific notation, hue wrapping and four angle units. The reference must contain several green shades or both green and blue bands. |
| [hwb-001](../third_party/wpt/css/css-color/hwb-001.html) and [hwb-003 through 005](../third_party/wpt/css/css-color/hwb-005.html) | 4 passes | White and black contributions produce solid squares, including gray when their sum reaches or exceeds 100%. |
| [named-001](../third_party/wpt/css/css-color/named-001.html) | Pass | A 160px `rebeccapurple` square covers the red fallback and matches the hex reference. |
| [Attribute selectors](#attribute-selectors-and-dom-reads) | 6 passes | Presence, exact values, language prefixes, space-separated tokens, uppercase HTML names and repeated conditions on one element. |
| [Negated attributes](../third_party/wpt/css/selectors/old-tests/css3-modsel-54.xml), [classes](../third_party/wpt/css/selectors/old-tests/css3-modsel-59.xml), [IDs](../third_party/wpt/css/selectors/old-tests/css3-modsel-60.xml) and [empty operands](../third_party/wpt/css/selectors/old-tests/css3-modsel-184d.xml) | 8 passes | The reference requires lime glyphs and no red. The tests include inherited text colors and all three substring operators. |
| [Relational matching](../third_party/wpt/css/selectors/has-style-sharing-007.html) | Pass | Two purple squares precede one blue square. The selector distinguishes otherwise similar elements with and without a descendant span. |
| [Filtered child positions](../third_party/wpt/css/selectors/nth-child-of-has.html) | 5 passes | Attribute, class, `:has()`, `:not()` and [nested position](../third_party/wpt/css/selectors/nth-child-of-nth-child.html) filters must leave a solid 100px green square. |
| [Filtered reverse positions](../third_party/wpt/css/selectors/nth-last-child-of-classname.html) | 3 passes | Two or three lime text bands match their references, including both [style sharing](../third_party/wpt/css/selectors/nth-last-child-of-style-sharing-1.html) cases. |
| [Nested negation](../third_party/wpt/css/selectors/old-tests/css3-modsel-83.xml) | Pass | A paragraph selected through two negations paints a green background with black text. |
| [CSS2 siblings](../third_party/wpt/css/CSS2/selectors/sibling-selector-001.xht) and [mixed combinators](../third_party/wpt/css/selectors/old-tests/css3-modsel-87.xml) | 7 passes | Whitespace, comments and text nodes do not break adjacency. Consecutive sibling relationships retain all possible earlier matches. |
| [selector-structural-pseudo-root](../third_party/wpt/css/selectors/selector-structural-pseudo-root.html) | Pass | Ten child and type selectors must match the root for the entire 800 × 600 viewport to turn green. |
| [display-flex-001](../third_party/wpt/css/css-flexbox/display-flex-001.htm) | Pass | Two 150px children stretched to fill a green 300 × 100 rectangle. |
| [flex-001](../third_party/wpt/css/css-flexbox/flex-001.htm) | Pass | The first run differed by 45,000 pixels because `flex: 1 0 auto` was ignored. With automatic bases for empty items the blue and orange halves match exactly. |
| [align-content-001](../third_party/wpt/css/css-flexbox/align-content-001.htm) through [006](../third_party/wpt/css/css-flexbox/align-content-006.htm) | 6 passes | Multiple flex lines cover the red bands. The [space-between test](../third_party/wpt/css/css-flexbox/align-content-004.htm) needs a repeating linear gradient. |
| [align-content-007](../third_party/wpt/css/css-flexbox/align-content-007.htm) | Pass | An oversized item in a wrap-reverse container shows its green bottom half through a 200px square clip. |
| [Wrapped flex alignment](../third_party/wpt/css/css-flexbox/flexbox_align-content-center.html) | 7 passes | Three labeled boxes on two lines match absolute-position references for six alignment modes, including fixed and automatic item heights under stretch. |
| [Flex order](../third_party/wpt/css/css-flexbox/flex-order.html) and [negative values](../third_party/wpt/css/css-flexbox/flexible-order.html) | 2 passes | Ordered squares and labeled blocks match explicit reference arrangements. The second pair uses floats and tests only the ordering of three fixed widths that fit the container. |
| [Reversed column wrapping with order](../third_party/wpt/css/css-flexbox/flexbox_order.html) | Pass | Four colored labels match the floated reference after both axes reverse. |
| [Ordinary inline text](../third_party/wpt/css/css-flexbox/flexbox-order-only-flexitems.html) | Pass | The order property on spans leaves the words in document order. |
| [Wrapped flex columns](../third_party/wpt/css/css-flexbox/flexbox_flow-column-wrap.html) | 4 passes | Four labels match floated reference boxes with both column directions and both wrapping directions. |
| [Flex line distribution](../third_party/wpt/css/css-flexbox/flex-align-content-space-around.html) | 5 passes | Four green labels on red match float references for center, start, end, space-around and space-between. |
| [Float margins](../third_party/wpt/css/CSS2/floats/float-avoids-float-with-margin-001.html) 001–008 and [012](../third_party/wpt/css/CSS2/floats/float-avoids-float-with-margin-012.html) | 9 passes | Floats and independent blocks fit beside or fall below prior floats. The boxes are empty and use pixel lengths, so the linked Ahem stylesheet is unnecessary. |
| [Narrow lines beside a float](../third_party/wpt/css/CSS2/floats/float-no-content-beside-001.html) | Pass | A long word moves below the blue box with or without leading whitespace. |
| [Grid vertical distribution](../third_party/wpt/css/css-grid/alignment/grid-align-content-space-between-001.html) | Pass | A column flex reference and the grid both leave a 50px gap between 25px green bands. Cell positions coincide with auto-placement. |
| [Grid end alignment](../third_party/wpt/css/css-grid/alignment/grid-align-content-end-001.html) | Pass | A 50px row sits at the bottom of a 100px grid area with a 10px border. The explicit cell coincides with auto-placement. |
| [align-items-001](../third_party/wpt/css/css-flexbox/align-items-001.htm), 002, 003 and 005 | 4 passes | Center, flex-start, flex-end and stretch cover each red band with green. |
| [Flex item alignment](../third_party/wpt/css/css-flexbox/flexbox_align-items-center-2.html) and [individual overrides](../third_party/wpt/css/css-flexbox/flexbox_align-self-center.html) | 12 passes | Compare three colored items and their text against absolutely positioned references. The runner also checks the ink and gutters. |
| [justify-content-001](../third_party/wpt/css/css-flexbox/justify-content-001.htm) through [005](../third_party/wpt/css/css-flexbox/justify-content-005.htm) | 5 passes | Center, flex-start, flex-end, space-between and space-around cover red gradient bands with blue and orange items. The resulting 300 × 100 area has two solid halves. |
| [grid-justify-content-end](../third_party/wpt/css/css-grid/alignment/grid-justify-content-end-001.html) and [space-between](../third_party/wpt/css/css-grid/alignment/grid-justify-content-space-between-001.html) | 2 passes | The runner independently checks the 50px end offset and the 50px gap in the flex reference. The explicit grid placements coincide with source order. |
| [background-size-041](../third_party/wpt/css/css-backgrounds/background-size-041.html) and [042](../third_party/wpt/css/css-backgrounds/background-size-042.html) | 2 passes | A 200px or 50% width with automatic height gives a centered 200 × 400 gradient. The guard checks both walls, both gutters and the entire color ramp. |
| [Angular hints](../third_party/wpt/css/css-images/conic-gradient-calc-angle-percentage.html) | 1 pass | A full-turn transition hint and clamped stops yield two green squares and a blue square with a green quadrant. |
| [Tiled conic gradient](../third_party/wpt/css/css-images/tiled-conic-gradients.html) | 1 pass | A single tiled gradient matches 25 empty inline blocks. The guard checks every square in the 10 × 10 checkerboard. |
| [Angular comparisons](../third_party/wpt/css/css-images/conic-gradient-math-function-percentage.html) | 1 pass | Four lime quadrants on blue check the same quarter turn expressed via min, max, calc and clamp. |
| [Conic gradients](../third_party/wpt/css/css-images/conic-gradient-angle.html), including [shifted centers](../third_party/wpt/css/css-images/conic-gradient-center.html), normalization, double stops, [repetition](../third_party/wpt/css/css-images/repeating-conic-gradient.html) and [out-of-range stops](../third_party/wpt/css/css-images/out-of-range-color-stop-conic.html) | 10 passes | The guards check all quadrants, halves or the entire solid blue square, independently of the angular sampler. |
| [tiled-radial-gradients](../third_party/wpt/css/css-images/tiled-radial-gradients.html) | 1 pass | A shifted 300 × 200 tile matches two independently positioned ellipses. The reference guard checks their radii and colors across the full 600 × 200 area. |
| [linear-gradient-1](../third_party/wpt/css/css-images/linear-gradient-1.html) and [linear-gradient-2](../third_party/wpt/css/css-images/linear-gradient-2.html) | 2 passes | Inferred positions match an explicit midpoint. The runner independently checks all 120,000 pixels of the black, red and gold reference. |
| [grid-item-percentage-size-in-positioned-grid-001](../third_party/wpt/css/css-grid/grid-items/grid-item-percentage-size-in-positioned-grid-001.html) | Pass | A half-size grid item in an absolutely positioned grid matches the [100px green square](../third_party/wpt/css/css-grid/grid-items/grid-item-percentage-size-in-positioned-grid-001-ref.html). |
| [grid-minimum-size-grid-items-010](../third_party/wpt/css/css-grid/grid-items/grid-minimum-size-grid-items-010.html) and [019](../third_party/wpt/css/css-grid/grid-items/grid-minimum-size-grid-items-019.html) | 2 passes | Fixed and percentage tracks constrain the green item despite its larger child. Both match the [green square](../third_party/wpt/css/reference/ref-filled-green-100px-square.xht). |
| [grid-item-grid-container-percentage-rows-001](../third_party/wpt/css/css-grid/grid-definition/grid-item-grid-container-percentage-rows-001.html) | Pass | A nested percentage row covers half the [bordered magenta square](../third_party/wpt/css/css-grid/grid-definition/grid-item-grid-container-percentage-rows-001-ref.html) with cyan. |
| [grid-item-containing-block-003](../third_party/wpt/css/css-grid/grid-items/grid-item-containing-block-003.html) and [004](../third_party/wpt/css/css-grid/grid-items/grid-item-containing-block-004.html) | 2 passes | Items in ordinary and absolutely positioned grids use the 100px track as their containing block. Both match the [green square](../third_party/wpt/css/reference/ref-filled-green-100px-square.xht). |
| [grid-repeat-integer-001](../third_party/wpt/css/css-grid/grid-definition/grid-repeat-integer-001.html) | Pass | Four 25px columns fill the [green square](../third_party/wpt/css/reference/ref-filled-green-100px-square-only.html). |
| [grid-repeat-integer-002](../third_party/wpt/css/css-grid/grid-definition/grid-repeat-integer-002.html) | Pass | Four 25px rows fill the same square. |
| [grid-repeat-integer-003](../third_party/wpt/css/css-grid/grid-definition/grid-repeat-integer-003.html) | Pass | A two-track pattern between fixed columns repeats in both rows. |
| [white-space-wrap-after-nowrap-001](../third_party/wpt/css/css-text/white-space/white-space-wrap-after-nowrap-001.html) | Pass | Across eight nested whitespace cases, line positions match forced breaks. The runner checks every border and both lines of text in each box. |
| [text-align-last-wins-001](../third_party/wpt/css/css-text/text-align/text-align-last-wins-001.html) | Pass | The forced and final lines both match the right-aligned reference. The runner checks for ink at the right edge on both lines inside the 300px box. |
| [text-decoration-line](../third_party/wpt/css/css-text-decor/text-decoration-line.html) | Pass | Twelve continuous strokes across an 880px page check shorthand and longhand precedence, invalid lists and nested spans. |
| [text-decoration-shorthands-001](../third_party/wpt/css/css-text-decor/text-decoration-shorthands-001.html) | Pass | An explicit `auto` thickness produces the same green underline as the default. |
| [text-decoration-subelements-004](../third_party/wpt/css/css-text-decor/text-decoration-subelements-004.html) and [005](../third_party/wpt/css/css-text-decor/text-decoration-subelements-005.html) | 2 passes | Underlines reach the text of nested blocks and span the wrapped lines. |
| [Percentage flex bases](#percentage-flex-bases) | 3 passes | Four labeled items match inline-block references at 128px per item, or 48px after shrinking. |
| [Flex basis](../third_party/wpt/css/css-flexbox/flex-basis-002.html) | 8 passes | Whole pixels, percentages, zero and automatic bases, including [0% in an indefinite column](../third_party/wpt/css/css-flexbox/flex-basis-010.html) and [100% inside a nested flex container](../third_party/wpt/css/css-flexbox/flex-basis-012.html). |
| [Flex growth](../third_party/wpt/css/css-flexbox/flex-grow-002.html) and [shrinkage](../third_party/wpt/css/css-flexbox/flex-shrink-005.html) | 8 passes | Negative margins position the covers. Items with fractional factors can leave free space or paint beyond the container. A zero shrink factor preserves the full basis. |
| [mq-invalid-media-type-001](../third_party/wpt/css/mediaqueries/mq-invalid-media-type-001.html) | Pass | The [XHTML reference](../third_party/wpt/css/reference/ref-filled-green-100px-square.xht) supplies its stylesheet through CDATA. |

### Flex and background verification

On macOS arm64 the Debug and ASan/UBSan builds each passed 37/37. Portable SDL-free Release passed 24/24, SDL-free Release with Mac font fallback passed 26/26 and the atlas-only Release viewer passed 34/34. Those counts include one baseline check for the original three comparisons. Physical input and other operating systems remain unverified.

- The [core test](../tests/test_flex.c) verifies weighted and fixed widths, automatic bases, text wrapping, a gap wider than the row, fallback, zoom, focus and recovery after a command limit failure.
- The [offscreen test](../tests/test_flex_paint.c) compares every painted pixel and logical link hit against expected rectangles in two nested rows. It uses clipped strips with a scroll offset, 100% and 200% zoom and both backing densities. The outer row uses a border-box height capped by a maximum height.
- The [reading corpus](../tests/test_corpus.c) now checks every width from 599 to 645 around the media breakpoint and the 620px main column cap. Selection spans the first link and second heading. At 800px the guide is 445px tall, down from 575px. Heights remain 597px at 550 and 707px at 320. West Ridge retained the 32px minimum gap over its full sweep.
- The [Cocoa test](../tests/test_corpus_window.c) dragged across columns, preserved the selection through width and zoom changes without reparsing, tabbed to both links, clicked through to the log and went Back using synthetic SDL events. Before and after window captures confirmed that the page color now covers the viewport below the guide. The original first page, reading controls and West Ridge window tests also passed on Cocoa.

| Portable Release page | Mean reflow | Mean repaint | Peak view allocation |
| --- | ---: | ---: | ---: |
| The quiet hour | 51.3 µs | 1.37 ms | 218,056 bytes |
| Observation key | 24.0 µs | 1.21 ms | 123,632 bytes |
| Station guide | 57.7 µs | 1.04 ms | 145,816 bytes |
| Framing the hills | 31.1 µs | 1.64 ms | 473,008 bytes |
| West Ridge | 93.3 µs | 2.40 ms | 355,904 bytes |

The guide now repeats the cascade at each change of width. Repaint times fell across the corpus after removing duplicate background fills, though this run does not isolate that change.

### Grid layout

Open [Evening directory](../examples/almanac/directory.html) through **All entries** in Station guide. Its four links follow source order across two columns at 560 CSS pixels and above. The narrower view stacks all four. The first row grows as the essay summary wraps. The row gap is 12px and the column gap is 16px.

```sh
./build/srvr-browser --site examples/almanac directory.html
./build/test_directory_window examples/almanac build/review
./build-core/test_corpus examples/almanac --sweep
./build-core/test_framing examples/site --sweep
```

The [CSS Grid](https://www.w3.org/TR/css-grid-1/#track-sizing) subset places in-flow block children across each row by default. [Column flow](#column-auto-placement) fills each column from top to bottom. Whitespace, absolutely positioned items and children with `display:none` take no cells. An incomplete row keeps the same column widths.

- `grid-template-columns` accepts absolute lengths rounding to 0–32,767px, percentages through 1,000% in steps of 0.01%, or nonnegative `fr` weights up to 32,767 in steps of 0.0001. The default is one full-width column. Fixed tracks and gaps take precedence when space runs out.
- `grid-template-rows` accepts the same absolute lengths, percentages and flexible weights. Percentage rows use the inner height, with a second sizing pass when the tracks determine the container height. Additional rows default to the height of their tallest item. Shorter static auto-height items stretch by default unless they have a height cap or positioned descendants. [Item alignment](#item-alignment) applies within each track.
- [`grid-auto-rows` and `grid-auto-columns`](#implicit-grid-tracks) size tracks outside the explicit templates.
- [Numeric placement](#numeric-grid-placement) supports signed line numbers and spans when all in-flow items have definite positions on both axes and row sizes can be resolved before layout. Single-cell items can also [lock to a row or column](#negative-lines-and-locked-items).
- Both axes support [`minmax()`](#grid-track-minimums) with a nonnegative absolute length, zero or percentage as the minimum and an `fr` maximum. [Fixed ranges](#fixed-minimum-and-maximum-grid-tracks) can use lengths or percentages at either end.
- [Explicit grid shorthands](#explicit-grid-shorthands) accept `grid: rows / columns` and `grid-template: rows / columns`.
- Both templates accept `none` and [integer repeat groups](https://www.w3.org/TR/css-grid-1/#repeat-notation) mixed with individual tracks. Each axis has a limit of eight explicit tracks. Nested repeats and overlong lists invalidate the declaration. `gap` accepts one or two nonnegative absolute lengths, with `row-gap` and `column-gap` available separately.
- List containers and grids with direct images, line breaks, direct form controls or non-whitespace text use ordinary flow. The engine does not yet implement general intrinsic minimum sizing, arbitrary mixtures of automatic and explicit placement, automatic repeat counts or general alignment.

The [grid tests](../tests/test_grid.c) cover track geometry, zoom, overflow, clipping, hit testing and fallback. A fixed-height row initially let Find reach a line hidden below the row. Computing the height before laying out the contents corrected the clip and the containing block for positioned descendants. Each new pinned grid comparison went from 10,000 different pixels before grid support to zero.

### Font shorthand metrics

The [font shorthand](https://www.w3.org/TR/css-fonts-4/#font-prop) contributes separate size and line-height declarations to the cascade. For example, `font: 12px/1.5 Ahem` advances lines by 18px. Omitting the slash resets line height to normal. [Line tests](../tests/test_line_height.c) cover invalid families, shorthand priority, custom property substitution, changes of class, zoom and link targets. The parser recognizes common style, weight, variant and width descriptors. The host still chooses the actual face. The shorthand does not change glyph weight, slant or family.

A comparison of 335 computed size and line-height pairs against Chrome went from 188 differences to zero. A wider 397-case comparison retained 38 differences. These involve unquoted family names containing keywords, sizes outside the 8–96px range and rounding fractional sizes to whole pixels. The shorthand does not support system font keywords, oblique angles or the full grammar for escaped family names.

### Inherited line height

Open [The quiet hour](../examples/almanac/index.html) through site mode to load [reading.css](../examples/almanac/reading.css). The article uses `line-height: 1.625` and restores `normal` for headings. The quotation and log use `1.5em`, and the list uses `150%`. At 100% zoom, the article’s 16px text advances 26px between baselines. Drag across the link, narrow the window and use Find to check the new selection position.

```sh
./build/srvr-browser --site examples/almanac index.html
ctest --test-dir build -R '^(css|line_height|line_height_paint|corpus|corpus_window|reading_window|zoom_window)$' --output-on-failure
./build/test_corpus examples/almanac --sweep
```

The [line box calculation](architecture.md#from-bytes-to-pixels) accepts `normal`, `inherit`, unitless numbers and lengths in `px`, `em`, `rem` and percentages. Values must be nonnegative and have at most three fractional digits. The maximum is 100 for a factor or font-relative length, 16,384px or 10,000%. Unsupported declarations leave earlier valid values in effect. Zero and small values can overlap lines. Block clips still crop overhanging glyphs. Vertical alignment other than the shared baseline remains outside this subset.

The [cascade tests](../tests/test_css.c) check inheritance, order, bounds, overrides and media changes. The [geometry tests](../tests/test_line_height.c) exercise mixed sizes, odd leading, wrapped lines, forced breaks, preformatted blank lines, list markers and failed zoom recovery. The [SrvrUI paint test](../tests/test_line_height_paint.c) checks the selection band, link hits and accessibility bounds at 100% and 150% zoom, with 1× and scrolled 2× backing.

**Mac results for line spacing.** On the atlas, the article grew from 957 to 1,035 logical pixels at 320px wide and from 693 to 731 at 800px. The directory kept the same height at all three sample widths. The 25,012-layout sweep agreed across Release atlas, SDL-free and ASan/UBSan builds. Cocoa at 2× and the dummy driver at 1× exercised selection, Find, keyboard navigation and zoom. The four leak checks covered style, line geometry, selection paint and the reading corpus.

The initial line-height change passed 1,340 tests in thirteen configurations with no failures. Three AppKit input checks skipped on the locked Mac. A follow-up reproducer then caught the missing contribution of an outer span when its child reset the spacing. The corrected version passed 69 focused tests in four configurations and all 85 tests in the XPC build. Regression cases include split words, retained and discarded spaces, consecutive breaks, preformatted spans and an inline checkbox. Fourteen window captures per driver were byte-identical before and after this correction. The child and XPC service each preserved all 52 reference frames and agreed on 40 line-height trials covering equivalent factors and lengths plus the natural spacing control.

### Text decoration

The [line and color properties](https://www.w3.org/TR/css-text-decor-3/#line-decoration) accept `none` or combinations of `underline`, `overline` and `line-through`, plus opaque text colors and `currentColor`. The `text-decoration` shorthand accepts a contiguous group of line names, a color, `solid` and `auto` thickness in any order. Omitted components reset to their defaults. Legacy `blink` parses without animation. A malformed declaration leaves the previous winners intact.

Links, `u` and `ins` default to underline. The `s`, `strike` and `del` elements default to line-through. An author rule on the link can remove its underline while preserving the link target and focus highlight. A nested span with `text-decoration:none` still shows a line from its ancestor.

The [paint tests](../tests/test_decoration_paint.c) check line positions, originating colors, selection, fallback glyphs, linked image alternatives, clipping and paint budget exhaustion. Lines use one logical pixel, with two for a focused link underline. A repeated line uses the nearest origin’s color. Other thicknesses, patterned lines, ink skipping, multiple overlapping lines of the same kind and shared baselines across mixed font sizes remain outside the subset.

### Whitespace and character widths

[CSS Text](https://www.w3.org/TR/css-text-3/#white-space-property) controls both how text collapses and where lines break. The [cascade](../src/css/css.c) accepts the four modes below and the keywords `initial`, `inherit` and `unset`. A `nobr` element defaults to `nowrap`. Author rules can override that default.

| Mode | Spaces and tabs | Newlines | Soft wrapping |
| --- | --- | --- | --- |
| `normal` | Collapse | Collapse | Yes |
| `nowrap` | Collapse | Collapse | No |
| `pre-line` | Collapse | Keep | Yes |
| `pre` | Keep, with tabs expanded to eight spaces | Keep | No |

A `br` forces a line break in all four modes. [Paint comparisons](../tests/test_wrap_paint.c) exercise nested inline elements, empty lines, selection, and `wbr` in a nonwrapping run. Oversized runs still clip to their content area. `pre-wrap`, `break-spaces` and full Unicode line breaking remain open.

[Character widths](https://www.w3.org/TR/css-values-4/#ch) work in `width` and `max-width`. For example, `width:10ch` uses ten times the measured advance of the digit 0 in the element’s font. The [width tests](../tests/test_ch_width.c) vary the glyph metrics at different zoom levels. A failed measurement or overflow leaves the previous layout intact. The parser keeps two fractional digits and caps the specified quantity at one million.

### Wrapping long words

Open [The first frost](../examples/field-record.html) and narrow the window to 320px. The recording filename wraps into two lines at 100% zoom and three at 125%. Drag from the beginning to the end, resize and click the last line to reach the notes. The archive path farther down the page wraps too.

```sh
./build/srvr-browser examples/field-record.html
ctest --test-dir build -R '^(css|overflow_wrap|wrap_unicode|wrap_paint|wrap_window|international)$' --output-on-failure
./build/test_wrap_paint examples/field-record.html --sweep
```

[CSS Text §5.4](https://www.w3.org/TR/css-text-3/#overflow-wrap-property) defines the inherited `overflow-wrap` property. The [cascade](../src/css/css.c) treats `word-wrap` as the same property, including source order, importance, media queries and explicit `inherit`. The default `normal` preserves clipping. Both `break-word` and `anywhere` permit [emergency breaks](architecture.md#from-bytes-to-pixels) without inserting a hyphen. The engine has no min-content sizing distinction yet.

All contributing runs must opt in. Preformatted lines keep their breaks. For non-ASCII words the [boundary provider](#portable-grapheme-boundaries) keeps each grapheme together across style changes. The [atlas test](../tests/test_wrap_unicode.c) compares pixels, selection and accessibility at 1× and 2×. The [Core Text test](../tests/test_international.c) checks a joined astronaut emoji. Full contextual shaping across fragments and lines remains open. The [core tests](../tests/test_overflow_wrap.c) cover words split across styles, denied breaks, sub-glyph widths, a 4,000-character measurement bound and recovery from failed reflow. The [paint test](../tests/test_wrap_paint.c) compares a wrapped link against explicit breaks at three zoom levels, including a scrolled 2× selection. The [window test](../tests/test_wrap_window.c) follows the last line of a link after selection, Find, resize and zoom. It checks the same accessibility handle, name and updated bounds throughout.

**Initial ASCII results.** The filename and path page passed 6,253 layouts in each of three configurations, including ASan/UBSan. The earlier 25,012-layout corpus retained its heights and selections. The article measured 747px tall at 800px and 929px at 320px. Six captures from the Cocoa window at 2× and the dummy driver at 1× showed the same logical heights and scroll offsets. The narrower view followed the last line to offset 449.

The full matrix including the nested line-height correction had **1,375 passes, 0 failures and 3 skips** across thirteen configurations. The locked Mac skipped only AppKit input. Twelve tests passed three consecutive sanitizer runs. Four leak checks found zero leaked bytes. The child and XPC service preserved 52 earlier frames and matched on 24 additional frames. Both rendered a 200,000-character word at 1,024px, rejected an 80,000-character word at 1px and rendered a smaller page afterward. In 256 seeded comparisons, emergency wrapping matched explicit breaks computed from isolated glyph advances in the earlier renderer.

### Portable grapheme boundaries

The portable engine now treats a base with a combining accent, a flag pair or a joined family emoji as one unit for selection and deletion. A text run can end inside a cluster. The [page tests](../tests/test_grapheme_view.c) check caret placement and Find across style boundaries, selection after reflow, field editing, composition and CRLF restored by character references. The original Core Text binding keeps its system boundary provider. Font coverage, shaping and the SrvrUI Find editor are separate concerns.

The [segmenter](../src/core/grapheme.c) implements [Unicode 16 extended grapheme clusters](https://www.unicode.org/reports/tr29/tr29-45.html#Grapheme_Cluster_Boundary_Rules). The [offline test](../tests/test_grapheme.c) checks every expected byte boundary from the [official fixture](../third_party/unicode/GraphemeBreakTest.txt) and exercises invalid UTF-8, long combining sequences and regional indicators. The [generator](../third_party/unicode/generate_grapheme.py) verifies the source hashes. Normal builds use the [checked-in table](../src/core/grapheme.inc) and need no generator or downloads. See the [Unicode license](../third_party/UNICODE-LICENSE.txt).

```sh
ctest --test-dir build -R '^(grapheme|grapheme_view|selection|field|field_window)$' --output-on-failure
mkdir -p build/unicode
base=https://www.unicode.org/Public/16.0.0/ucd
for path in auxiliary/GraphemeBreakProperty.txt DerivedCoreProperties.txt emoji/emoji-data.txt
do
  curl -fsSL "$base/$path" -o "build/unicode/${path##*/}"
done
python3 third_party/unicode/generate_grapheme.py build/unicode | cmp - src/core/grapheme.inc
```

The 1,093 Unicode 16 conformance cases passed in optimized and sanitized builds. After integration, all 49 focused checks passed across four Mac configurations. Both atlas and Core Text viewers passed the Cocoa field and choice checks with synthetic events. Five focused checks passed three sanitizer runs each. The segmenter and view clients each reported zero leaked bytes.

**Unicode wrapping results.** At 320px the archive folder in [The first frost](../examples/field-record.html) used to clip after `/En`. It now wraps onto a second line. Find `Novembre/EntréeDuVerger` and widen the window to 800px. The match survives the change back to one line. The dummy and Cocoa drivers agreed on logical geometry with both font backends. Both the filename and folder matches survived 6,253 layouts each in three configurations. The four-page corpus also passed all 25,012 layouts in each configuration.

Across thirteen Mac configurations, **1,414 tests passed, 0 failed and 3 skipped**. Only the AppKit input test skipped on the locked desktop. Sixteen tests passed three consecutive sanitizer runs and five leak checks reported zero bytes leaked. The child and XPC hosts preserved 58 earlier frames and matched on 24 further frames across the wrapping modes. All 256 seeded Unicode comparisons matched explicit breaks computed from cluster widths, including words split into one element per code point.

### Relative lengths and background colors

The [exposure timer](../examples/script-exposure.html) uses `36.25rem` for the maximum width, `1rem` for vertical footer padding and `rgb(228 235 232)` for the idle countdown. Resize through 540px to switch to compact spacing. Run the [script preview](../README.md#run-a-scripted-page-in-a-window) for the live countdown or use the ordinary viewer to inspect static layout.

- [Cascade tests](../tests/test_css.c) cover the one-to-four-value padding shorthand, individual sides, importance, specificity and invalid declarations. An invalid component discards the entire shorthand. Whole padding percentages from 0% through 1,000% use the containing width, even on the vertical sides.
- Width, height, both maximum dimensions, margins and padding accept nonnegative `em` and `rem` lengths. The parser retains up to two fractional digits and caps the magnitude at one million units. Resolution follows the font-size cascade and rounds to whole CSS pixels before zoom.
- [Box geometry](../tests/test_layout.c), [flex](../tests/test_flex.c), [grid](../tests/test_grid.c) and [navigation](../tests/test_interaction.c) cover offsets, border-box dimensions, images, clipping and fragment targets. A [pixel comparison](../tests/test_padding_paint.c) checks fixed and relative padding against explicit child margins at widths 317 and 180, at 1× and scrolled 2×.
- Foregrounds, backgrounds and borders accept [hex colors](https://www.w3.org/TR/css-color-4/#hex-notation), [RGB functions](https://www.w3.org/TR/css-color-4/#rgb-functions) and [named, HSL and HWB colors](#css-color-functions-and-keywords). Comma-separated RGB channels must use the same unit. Space-separated channels can mix numbers and percentages. The parser clamps and rounds each channel to a byte. Backgrounds and borders also accept `transparent`, four- and eight-digit hex and explicit alpha in RGB, HSL or HWB functions. The parser clamps alpha and rounds it to a byte. Fully transparent winners clear the earlier background. Foreground colors still require full opacity.
- [Alpha paint tests](../tests/test_alpha_paint.c) compare translucent block and inline colors to precomputed solid references over a known backdrop. They check nested fills, opaque borders, root and body propagation, scrolling, overflow and host clips, row padding and pixel-write counts.

### Borders and background clipping

The [CSS cascade](../src/css/css.c) resolves `currentColor` against the final text color. A background inherited through several parents can still use the descendant’s own color. Setting `color:currentColor` selects the inherited foreground.

- The [border shorthand](https://www.w3.org/TR/css-backgrounds-3/#the-border-shorthands) resets width, style and color together. Each longhand competes separately in the cascade. Widths accept absolute lengths, zero, or `thin`, `medium` and `thick` at 1, 3 and 5 CSS pixels. `border:solid` uses medium width and the current text color. `none` and `hidden` take no space. A transparent solid border retains its geometry. Blocks and images support [individual solid sides](../tests/test_border_sides.c) and one to four values for width, style and color. Where neighboring solid colors differ, the [painter](../src/srvrui/paint.c) splits each corner along the line from its outer vertex to its padding-box vertex. It computes each side’s pixel coverage before blending. This also draws triangles made from transparent borders around a zero-size box.
- Eight boxes with [variable border values](https://www.w3.org/TR/css-variables-1/#variables-in-shorthands) matched Chrome across all 204,800 pixels in two states at both densities. The previous build differed on 62,540 pixels. A separate comparison of eight corner and triangle cases fell from 11,864 differing pixels to 87 out of 102,400. The remaining differences were confined to unequal-width joins, with at most four levels of error per channel.
- Ten [CSS2 border comparisons](../third_party/wpt/css/CSS2/borders) cover all four physical sides, including pixel, pica and inch widths. Across both densities the count fell from 473,760 differing pixels to zero. A temporary copy of the 5px right-edge reference narrowed to 4px differed by 96 pixels at 1× and 384 at 2×. Cases requiring an external Ahem font stay outside this subset.
- [Background clipping](../tests/test_background_clip.c) supports `border-box` by default, `padding-box`, `content-box` and `inherit`. A single-color `background` shorthand resets clipping, while `background-color` preserves it. These rules affect block and image fills. The propagated canvas background still covers the viewport.
- [Image tests](../tests/test_image.c) check every pixel of a bordered bitmap in block and inline flow at both densities. [Border checks](../tests/test_alpha_paint.c) cover double blending at corners, empty content and stretched flex items.

### Textarea text

The [HTML parser](../src/html/html.c) reads `textarea` contents as [escapable raw text](https://html.spec.whatwg.org/multipage/parsing.html#rcdata-end-tag-name-state). It removes one initial line feed, decodes character references and preserves literal markup up to the matching end tag. An embedded style, link or script stays text. The [static fallback](../tests/test_page.c) preserves spaces and line breaks. Editing, submission and deferred-script support for pages containing a textarea remain outside this subset.

### Ordered list numbering

[The dawn count](../examples/countdown.html) uses a descending list with an explicit start and an ascending list with two resets. The first ends at zero. The second displays 1, 10, 11 and 15. The [numbering rules](https://html.spec.whatwg.org/multipage/grouping-content.html#the-ol-element) use the presence of `reversed` for direction. A [list item value](https://html.spec.whatwg.org/multipage/grouping-content.html#the-li-element) sets the current marker and determines where the next one continues.

```sh
./build/srvr-browser examples/countdown.html
ctest --test-dir build -R '^list_' --output-on-failure
./build/test_list_paint examples/countdown.html --sweep
```

- [Parser tests](../tests/test_list_html.c) cover decoded references, duplicate attributes, signs, zero, malformed numbers and overflow. We accept the [HTML integer prefix](https://html.spec.whatwg.org/multipage/common-microsyntaxes.html#rules-for-parsing-integers) within signed 32-bit range. Out-of-range attributes are ignored. Automatic continuation uses signed 64-bit arithmetic.
- [Layout tests](../tests/test_list_numbers.c) check negative and multi-digit labels, aligned text, nested lists, omitted end tags and renumbering after a media query hides an item. This subset numbers direct block items in ordinary flow. Unordered lists keep their dash. CSS counters, custom marker styles and full list ownership rules remain open.
- [Paint tests](../tests/test_list_paint.c) check all ten labels, marker ink at 1× and 2×, link hits, selection and focus. The selected phrase and link survived 6,253 layouts in each of four builds. [Window tests](../tests/test_list_window.c) reached the final item at 125% zoom and followed the link back to the header without a second parse. Cocoa and dummy captures agreed on page height and scroll position with both font configurations.
- Thirteen Mac configurations recorded **1,532 passed, 0 failed and 3 skipped** after rerunning the AppKit build following a [reload timeout](#request-completion). Only `appkit_input` skipped while locked. All 187 renderer and thirteen installed consumer checks passed. Thirty-seven tests passed three sanitizer runs each. Ten leak checks reported zero leaked bytes. Both transports matched the 70 stored frames and produced identical pixels on seven countdown views.

### Alignment and named references

[Evening crossings](../examples/ferry.html) pairs a centered route heading with a two-column grid. The stop names start at the left and times finish at the right. A centered link leads to a checkbox. The return link sits at the right edge of the footer.

```sh
./build/srvr-browser examples/ferry.html
ctest --test-dir build -R '^(text_align|align_paint|align_window|entities)$' --output-on-failure
./build/test_align_paint examples/ferry.html --sweep
```

- [Alignment tests](../tests/test_text_align.c) cover automatic and forced breaks, preformatted lines, overflow, inheritance and width-dependent realignment without reparsing. This [CSS Text subset](https://www.w3.org/TR/css-text-3/#text-align-property) implements `left`, `center`, `right` and explicit `inherit`. In horizontal left-to-right flow `start` maps to left and `end` maps to right. [Last-line alignment](#paragraph-alignment) also supports these positions. Justification and bidirectional layout remain open.
- The [SrvrUI test](../tests/test_align_paint.c) compares a centered link and right-aligned checkbox against explicit margins, including the background and a partial selection. It checks every canvas byte at 1× and at scrolled 2×, hit edges and accessibility geometry. The [viewer test](../tests/test_align_window.c) checks grid padding, clicks the link and checkbox, zooms to 125%, resizes and follows the return link.
- The [reference tests](../tests/test_entities.c) exercise 2,125 named references and the 106 legacy spellings that can omit their semicolon. They cover [attribute ambiguity and longest match](https://html.spec.whatwg.org/multipage/parsing.html#named-character-reference-state), two-scalar expansions, nonbreaking space, preformatted newlines, selection and Find. Glyph coverage depends on the font backend.
- The [numeric decoder](../src/html/html.c) consumes consecutive decimal or hexadecimal digits with an optional semicolon. It leaves a reference without digits literal, substitutes U+FFFD for zero, surrogates and values beyond U+10FFFF, and handles the [HTML C1 replacements](https://html.spec.whatwg.org/multipage/parsing.html#numeric-character-reference-end-state). The test covers all 32 C1 positions, long digit runs, attributes, raw style text and leading line feeds in `pre`. The parser does not report individual recoverable reference errors.
- The [generator](../third_party/whatwg/generate_entities.py) reads the [WHATWG JSON data](https://html.spec.whatwg.org/entities.json) and checks its SHA-256 digest. Run `python3 third_party/whatwg/generate_entities.py entities.json` to regenerate the [table](../src/html/entities.h) on standard output. The names and sequences also matched the local Python HTML5 table. The development package includes the [upstream notice](../third_party/whatwg/LICENSE).

An independent comparison using Python’s HTML5 names matched all 106 pairs of rendered pages, including four suffix cases for legacy names in attributes. The [deferred script tests](../tests/test_deferred.c) resolve both `tag&period;js` and `tag&#46js` to `tag.js` and reject a newline introduced by a reference. Each spelling produced the same four script preview frames as the literal filename.

The ferry page retained the selected phrase, focus and checked ticket across 6,253 layouts per build, covering every width from 320 to 800 and all thirteen zoom settings in four builds. For each of Cocoa and the dummy video driver, all five viewer captures matched byte for byte between the Core Text and atlas-only configurations. See the [combined results](#mac-verification-on-december-23-2026).

### M4 verification

The [reading corpus](#reading-corpus) now includes four almanac pages. The Mac viewer supports [selection and Find](#selection-and-find), [zoom](#zoom-and-type-sizes), [font fallback](#multilingual-text), [responsive images](#responsive-images-and-clipping), [positioning](#positioning-and-stacking), [width queries](#width-media-queries), [flex rows](#flex-rows) and [grid layout](#grid-layout) within the limits recorded above. The [pinned subset](#pinned-reftest-baseline) has 110 passes, zero failures and zero skips.

- The [corpus sweep](../tests/test_corpus.c) checked all widths from 320 to 800 inclusive at each of 13 zoom settings from 50% to 300%. All 25,012 layouts preserved the text and selected passage with one parse per page, no fully clipped text runs and no horizontal clipping. Portable Release and ASan/UBSan agreed. Earlier narrow, high-zoom runs exposed clipped words including “Observation”. The [shared stylesheet](../examples/almanac/reading.css) now reduces spacing and type at the smallest CSS widths. West Ridge retained a minimum 32px gap over 6,253 layouts.
- The [Cocoa test](../tests/test_directory_window.c) used synthetic SDL events to open the directory, drag a selection across rows, resize through 559 and 560px, zoom, visit four links by keyboard, open Sketch at dusk and go Back. The window returned to scroll offset 403 at 320px. The page measured 759px tall at 320px wide and 467px tall at 800px. Captures also showed the focused Observation key at 300%. The corpus, reading, zoom and ridge window checks passed again.
- On macOS arm64 the Debug and ASan/UBSan viewers each passed 39/39 tests. SDL-free Release passed 25/25 with the atlas and 27/27 with Mac font fallback. The atlas-only Release viewer passed 36/36. Physical input, system clipboard integration outside the test driver and other operating systems remain unverified.

| Portable Release page | Mean reflow | Mean repaint | Peak view allocation |
| --- | ---: | ---: | ---: |
| The quiet hour | 88.6 µs | 1.36 ms | 240,272 bytes |
| Observation key | 61.9 µs | 1.20 ms | 147,104 bytes |
| Station guide | 68.1 µs | 1.05 ms | 156,824 bytes |
| Evening directory | 76.8 µs | 1.70 ms | 220,664 bytes |
| Framing the hills | 31.5 µs | 1.63 ms | 481,968 bytes |
| West Ridge | 95.3 µs | 2.40 ms | 368,104 bytes |

Compared with the [flex measurements](#flex-and-background-verification), the first two almanac pages now repeat the cascade on width changes because their shared stylesheet contains media queries. Computed styles also reserve space for explicit tracks. The measurements include both changes. Peak view allocation excludes the host window and backing surface.

M4 meets the declared local corpus exit criteria.

### M5 transport investigation

The [optional adapter](../src/host/curl.c) uses [libcurl multi](https://curl.se/libcurl/c/libcurl-multi.html) with a single active transfer. Its [nonblocking progress call](https://curl.se/libcurl/c/curl_multi_perform.html) fits the existing owner-thread event loop and the C11 offscreen consumer. The Mac build uses the system library and includes no vendored TLS implementation. Preserve the [curl license](https://curl.se/docs/copyright.html) if distributing a copy.

| Host | Transport and trust decision |
| --- | --- |
| macOS | The SDK supplied libcurl 8.7.1. The linked library reported SecureTransport and LibreSSL 3.3.6. Use a temporary [CA file](https://curl.se/libcurl/c/CURLOPT_CAINFO.html) with both [peer verification](https://curl.se/libcurl/c/CURLOPT_SSL_VERIFYPEER.html) and [host verification](https://curl.se/libcurl/c/CURLOPT_SSL_VERIFYHOST.html) enabled. The IP certificate uses a subject alternative name for 127.0.0.1. No keychain edits. |
| Windows | Evaluate the same adapter against [Schannel and the Windows root store](https://curl.se/docs/sslcerts.html) or a native [asynchronous WinHTTP session](https://learn.microsoft.com/en-us/windows/win32/api/winhttp/nf-winhttp-winhttpopen). Repeat explicit CA and wrong-name tests before enabling either. |
| Linux | Evaluate the installed libcurl TLS backend and its [CA bundle configuration](https://curl.se/docs/sslcerts.html). Verify explicit trust and cancellation on the target distribution. |
| SrvrOS | Defer transport selection and certificate integration to the current platform review. No OS changes are needed for this test profile. |

### Controlled HTTPS behavior

The [engine](../src/core/site.c) accepts a single port for the lifetime of a site. The [resolver](../src/core/https_url.c) enforces a narrow [origin](https://url.spec.whatwg.org/#concept-url-origin) and URL subset. Supported references include file-like relative paths, root-relative paths, fragments and exact absolute `https://127.0.0.1:PORT/path` URLs with a canonical decimal port. The engine percent-encodes decoded UTF-8 paths before transport. Other hosts, ports, schemes, user information, scheme-relative references, queries, directory targets, malformed escapes, encoded separators and traversal above the root are rejected. References are limited to 4,096 bytes. The decoded path and fragment fields each hold up to 1,023 bytes.

- The adapter allows [HTTPS only](https://curl.se/libcurl/c/CURLOPT_PROTOCOLS_STR.html) with [proxies disabled](https://curl.se/libcurl/c/CURLOPT_PROXY.html). Page and asset requests use GET. Only [controlled form submission](#controlled-form-submission) uses POST. Neither mode enables credentials, persistent state, cookies or downloads. It does not [follow redirects automatically](https://curl.se/libcurl/c/CURLOPT_FOLLOWLOCATION.html).
- The controller accepts up to five [redirects](https://fetch.spec.whatwg.org/#redirect-status) per resource, covering 301, 302, 303, 307 and 308. The final document path determines the base for relative resources and the committed history entry. Fragments stay out of requests.
- A successful GET response must be 200 with the expected [media type](https://www.rfc-editor.org/rfc/rfc9110.html#section-8.3.1) of `text/html`, `text/css` or `image/bmp`. Text can specify UTF-8. Other parameters and encodings are outside this profile. A failed document preserves the previous page. A missing stylesheet or image produces a warning and fallback. A byte limit violation aborts the whole navigation.
- The viewer uses a five-second [timeout per hop](https://curl.se/libcurl/c/CURLOPT_TIMEOUT_MS.html). The adapter bounds [response headers](https://curl.se/libcurl/c/CURLOPT_HEADERFUNCTION.html) at 32 KiB and checks [each body chunk](https://curl.se/libcurl/c/CURLOPT_WRITEFUNCTION.html) against the request's remaining allowance. The default limits are 1 MiB per text resource, 4 MiB per bitmap and 8 MiB of submitted response data per navigation. Each resource is parsed after its body arrives. The new page appears once its dependencies settle. There is no parallel fetching, progressive rendering or general web access.

### M5 verification

Follow the [loopback walkthrough](../README.md#try-the-loopback-https-site) to build and use the fixture. The server generates a fresh CA and leaf certificate for each invocation, listens only on loopback and serves scripted responses. The following commands run the targeted checks and save Cocoa window captures.

```sh
ctest --test-dir build-https -R https -V
mkdir -p build/review
python3 tests/https_server.py ./build-https/test_https_window build/review
```

- The [URL tests](../tests/test_https_url.c) and [scripted provider](../tests/test_https_site.c) cover normalization, rejected origins, reordering, stale redirect hops, cancellation after HTML parsing, rejected file and cross-port subresources, MIME errors, history and inherited fragments.
- The [offscreen transport test](../tests/test_https_transport.c) verified the linked stylesheet background and all four corners of the scaled bitmap. It rejected an unknown issuer and a trusted certificate for the wrong name, a redirect loop, redirects to a file and a different port, duplicate metadata, an attachment, compressed content, a wrong media type and an oversized stream without Content-Length. It also exercised a 200 ms timeout, cancellation, replacement, shutdown, cookie omission and 503 recovery. Tests ran with an unreachable HTTPS proxy configured in the environment.
- The [window test](../tests/test_https_window.c) ran with synthetic SDL events on Cocoa. It followed the redirect, started a delayed request by keyboard, resized and zoomed while pending, cancelled with Escape and repeated with the pointer and Stop. A 503 preserved the old document. Retry opened the failed destination and Back restored the index. Reviewed captures show the 40 × 40 tile, loading state, error and recovered page. A separate dummy-driver check of the real executable observed exactly `/start`, `/book/index.html`, `/book/theme.css` and `/book/tile.bmp`. Invalid CLI ports and off-origin paths failed before dispatch.

| macOS arm64 configuration | Loopback enabled | Default offline |
| --- | ---: | ---: |
| Debug viewer | 44/44 | 41/41 |
| ASan/UBSan viewer | 44/44 | 41/41 |
| SDL-free Release with atlas | 29/29 | 27/27 |
| Release viewer with atlas only | Unchecked | 38/38 |
| SDL-free Release with Mac fonts | Unchecked | 29/29 |

The extended subresource checks also passed separately in all eight builds. `otool -L` showed a direct libcurl dependency only in the enabled viewer. M5 meets its controlled-site exit criteria on this Mac. Other platforms, physical input and untrusted sites remain unqualified. Keep local file and directory modes offline.

### Checkboxes and activation

The [field checklist](../examples/checklist.html) exercises a form with two enabled checkboxes, a disabled item and links on either side. Open it as a single file. The initial state comes from the markup each time the document is loaded.

```sh
./build/srvr-browser examples/checklist.html
ctest --test-dir build --output-on-failure -R 'html|events|checkbox|interaction|links'
mkdir -p build/review
./build/test_checkbox_window examples/checklist.html build/review
./build-core/test_checkbox examples/checklist.html --sweep
```

- An [explicit label](https://html.spec.whatwg.org/multipage/forms.html#the-label-element) uses the first matching ID in tree order. A wrapping label uses its first labelable descendant. A nested link handles its own click. Disabled controls and controls without visible geometry are excluded from activation and Tab order. The [parser tests](../tests/test_html.c) include 2,000 forward references, duplicate IDs, character references and boolean attributes.
- [Space](https://www.w3.org/WAI/ARIA/apg/patterns/checkbox/) toggles the focused checkbox on key release. Auto-repeat leaves it unchanged. Changing focus or losing the window cancels the pending activation. Pressing and releasing on the same indicator or label also toggles it. Dragging away cancels the click. The checked state survives layout, media changes and zoom.
- The [view API](../include/srvr_browser/view.h) exposes a synchronous subset of [DOM dispatch](https://dom.spec.whatwg.org/#concept-event-dispatch). A host callback sees capture from the HTML root, one target visit, then bubbling to the root. It can cancel a click or stop propagation independently. A label click can be cancelled before focus and activation transfer to the checkbox. A link click can be cancelled before the host navigates.
- For a [checkbox](https://html.spec.whatwg.org/multipage/input.html#checkbox-state-(type=checkbox)), the control click exposes the proposed checked state. Cancellation restores the old value. An accepted click emits input and then change. Both events bubble and ignore cancellation. The [event tests](../tests/test_events.c) assert the path, event flags, rollback, nested link behavior, reentry rejection and state after a responsive rule hides the control.

### Checkbox verification

The [offscreen test](../tests/test_checkbox.c) checks 13 zoom settings at both densities with a scrolled, inset frame and padded stride. It compares hit regions and painted pixels for four focus and checked combinations and checks for a continuous checkmark. At 300% a 54px control inside a 48px content area initially exposed an incorrect full-width expectation in the test. Separate full-size and clipped cases now verify that the last six columns disappear from both paint and hit testing. Positioned overlays, disabled controls and fully clipped controls have separate checks.

The [Cocoa window test](../tests/test_checkbox_window.c) used synthetic SDL events. It exercised forward and reverse Tab traversal, key repeat, focus loss, pointer cancellation, explicit labels and wrapping labels. At 800 × 600 the page was 460px tall. At 320 × 260 and 110% zoom it was 614px tall. Tab scrolled to offset 259, revealing the control and its wrapped caption. Clicking “notebook” on the second line toggled the correct box. Window captures confirmed the checked state and the dark and gold focus ring.

The first width sweep found 76 clipped runs at 250% and 263 at 300%. The checklist now reduces padding and font sizes at 154 CSS pixels and below. The [shared sweep](../tests/reading_sweep.h) passed for all 6,253 width and zoom combinations with one parse, stable selection, focus and checked state, and no horizontal clipping. The earlier four-page corpus also passed all 25,012 combinations. Both runs used portable Release and ASan/UBSan.

| macOS arm64 configuration | Loopback enabled | Default offline |
| --- | ---: | ---: |
| Debug viewer | 47/47 | 44/44 |
| ASan/UBSan viewer | 47/47 | 44/44 |
| SDL-free Release with atlas | 31/31 | 29/29 |
| Release viewer with atlas only | Unchecked | 41/41 |
| SDL-free Release with Mac fonts | Unchecked | 31/31 |

The targeted parser, event, checkbox, corpus and applicable window tests passed again after the fixture and sweep updates. Physical input and other platforms remain unverified.

M6 remains open. The control is a two-state, zoomed 18px square. Custom indicator sizing, indeterminate state, form reset, general pointer capture, browser-wide DOM listeners and script handlers remain outside this increment. The viewer supports one host event observer per view. Submission is covered in the later form checks.

[Live checkbox tests](../tests/test_selector_checked.c) exercise `:checked` in CSS and selector queries. Click listeners see the proposed state and reflow. Canceling restores the old selection, layout and checked state. [Single-select tests](../tests/test_selector_option_checked.c) cover direct options, disabled choices and `:has()`. Selecting an option updates styling and hit geometry before input and change listeners run. Both controls preserve the old frame on style budget or allocation failure. Live radio state, optgroups, multiple selection and scripted selectedness writes remain open. The [default-state selector](../tests/test_selector_default.c) tracks source checkedness and selectedness separately from the live state. It also finds the first submit control for a form, including disabled submitters and explicit form associations. Duplicate IDs resolve in document order. [Indeterminate controls](../tests/test_selector_indeterminate.c) include progress elements without a value and initial radio groups without a checked member. [Combined tests](../tests/test_selector_form_state_combo.c) cover live updates, owner lookup and XHTML case sensitivity. A Chrome comparison matched 1,080 combined cases. The host lacks indeterminate checkbox state and live radio editing.

[Placeholder selectors](../tests/test_selector_placeholder.c) track committed value changes in supported text fields, including disabled and read-only fields. They can restyle an ancestor via `:has()`. Seven assertions from the [upstream test](../third_party/wpt/css/selectors/placeholder-shown.html) run in the native harness. The selector uses initial values on textareas and input types without editable state. Full value sanitization, matching a composition preview and drawing placeholder text remain open.

[Validity selectors](../tests/test_selector_validity.c) match `:valid` and `:invalid` in stylesheets and selector queries, including inside `:has()`. Forms aggregate their associated controls and fieldsets aggregate descendants. Disabled and read-only controls can be barred from validation. The supported constraints include required values, initial radio groups, initial textarea contents and length limits after user edits. A form with `novalidate` still matches according to its controls. Missing type, pattern, range and custom validity checks can cause false `:valid` matches. Multiple selection and edits to radio groups and textareas remain open.

[Trusted-host tests](../tests/test_script_validity.c) check the proposed checkbox state during a click, cancellation, edited text and a changed single selection. A failed restyle preserves the old value, selection, composition and painted links. A successful edit can hide the control, in which case its input listener sees the new value before focus moves.

### Single-line text fields

Try the [observation log](../examples/logbook.html) in a standalone window. Both enabled fields accept keyboard input. The third field is disabled. The longer field fills its containing block.

```sh
./build/srvr-browser examples/logbook.html
ctest --test-dir build --output-on-failure -R 'html|events|field|checkbox'
mkdir -p build/review
./build/test_field_window examples/logbook.html build/review
./build-core/test_field_paint examples/logbook.html --sweep
```

- The [HTML text state](https://html.spec.whatwg.org/multipage/input.html#text-(type=text)-state-and-search-state-(type=search)) subset covers missing, empty and case-insensitive `type=text`. Unsupported input types, including password, stay hidden. The parser and editor remove CR and LF. A field holds up to 1,024 UTF-8 bytes. Longer initial values reject the candidate document. An invalid or oversized edit leaves the committed value and selection intact.
- The [editing API](../include/srvr_browser/view.h) uses UTF-8 byte offsets for the field's own selection. It checks [extended grapheme boundaries](#portable-grapheme-boundaries) by default and composed character boundaries with the Mac provider. The [core tests](../tests/test_field.c) cover malformed input, grapheme joins, event order, atomic failure, reentry, replacement and responsive rules that hide a field. Actual value changes fire `input`. Moving focus away from a dirty field fires one `change`. Uncommitted previews emit neither event.
- The [viewer](../apps/viewer/field.c) maps pointer placement, drag selection, Shift+arrows, Home, End, Backspace, Delete and clipboard shortcuts. It uses [SDL text input](https://wiki.libsdl.org/SDL3/SDL_StartTextInput), positions the [input area](https://wiki.libsdl.org/SDL3/SDL_SetTextInputArea) at the caret and [dismisses pending composition](https://wiki.libsdl.org/SDL3/SDL_ClearComposition) on Escape, a pointer press, focus loss, resize or transfer to Find. Space inside the field is entered through committed text. The offscreen engine has no SDL dependency.
- The [paint tests](../tests/test_field_paint.c) inspect selection, caret, disabled controls, clipped long values, focus and hit testing at 1× and 2×. They cover clicking the visible start of a long value after blur. The [architecture notes](architecture.md#text-entry) explain why fields use the page text provider and how they share the window with Find.

The [window test](../tests/test_field_window.c) ran with synthetic SDL events on Cocoa. At 800 × 600 it replaced a location by dragging, edited the second field and previewed then committed Japanese text. The test also checked combining-mark deletion with the Mac text provider. At 320 × 380 and 110% zoom, the field scrolled horizontally to keep the caret visible. At 320 × 160 the page scrolled to offset 218 to reveal the caret again after Page Up and typing. Captures showed the focus border, composition underline, selected text and narrow fields. Clipboard round trips ran only with SDL's dummy driver to preserve the desktop clipboard.

The window checks also verify SDL's reported input rectangle against the engine caret before and during composition and after scrolling. An event for a different window leaves the value unchanged. The preview underline is checked in the rendered canvas.

The logbook sweep passed at all 6,253 combinations of 320–800 logical pixels and 13 zoom settings from 50% through 300% with both the SDL-free Release atlas and ASan/UBSan builds. The tests checked the three field rectangles against ancestor clips, selection and focus retention, unchanged document text and a single parse. The checklist and four reading pages passed their Release sweeps again.

| macOS arm64 configuration | Loopback HTTPS enabled | Offline |
| --- | ---: | ---: |
| Debug viewer | 50/50 | 47/47 |
| ASan/UBSan viewer | 50/50 | 47/47 |
| SDL-free Release with atlas | 33/33 | 31/31 |
| Release viewer with atlas only | Unchecked | 44/44 |
| SDL-free Release with Mac fonts | Unchecked | 33/33 |

Targeted field, interaction and applicable window checks passed again across all eight configurations after extending the input-area assertions. Physical input methods, the system clipboard and other operating systems remain unverified. The preview underlines the entire pending replacement. IME subrange selection, visual bidirectional movement, undo, validation, password entry and multiline editing are outside this increment. Field width and maximum width are supported. The default width is 240 CSS pixels capped to available space. Direct field children of flex and grid containers use the ordinary flow fallback.

### Read-only text fields

The [station report](../examples/readonly.html) pairs a fixed station ID with a required observer name. The parser follows the [HTML readonly rule](https://html.spec.whatwg.org/multipage/input.html#the-readonly-attribute). A read-only text field remains focusable and contributes to the encoded body. The attribute excludes an input from constraint validation even on checkboxes, which still toggle. It has no effect on a select.

```sh
./build/srvr-browser examples/readonly.html
ctest --test-dir build -R '^(readonly|readonly_window|script_controls|installed_consumer)$' --output-on-failure
./build/test_button_paint examples/readonly.html --sweep
```

- [Core checks](../tests/test_readonly.c) verify that insertion, deletion, composition and accessibility writes preserve the value and selection. The field exposes `SB_AX_FOCUS` without `SB_AX_EDIT`. Embedders can query `sb_view_field_readonly`. The script preview reads `.readOnly`.
- The [viewer check](../tests/test_readonly_window.c) drags across the ID, resizes the window, opens Find and returns to the form. It checks that only Find and the editable observer field own SDL text input. Enter from the station field reveals the missing name. Entering Sam produces `station=Ridge-07&observer=Sam`. The test exercises blocked Cut and Paste without changing the system clipboard.
- The [AppKit check](../tests/test_appkit.m) selects a range and reads it back, then attempts both a replacement and an edit to the selection. The [installed consumer](../tests/package/smoke.cpp) exercises both field types using only the published API.

Thirty-four focused checks passed across three Mac builds, along with the installed consumer. Six checks passed three runs each under ASan/UBSan with loopback HTTPS. The station report passed 6,253 layouts in each of four builds. Cocoa and dummy captures agreed on logical geometry. Five clients reported zero bytes leaked. The [full rerun](#paint-work) included read-only fields.

### Text field lengths

[Tag a sighting](../examples/tag.html) pairs a required three-to-six-unit tag with an optional place. The [HTML length rules](https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#attr-fe-maxlength) permit checking committed edits at submission. The viewer retains the whole edit within the existing 1,024-byte field capacity. A supplementary character counts as two [UTF-16 code units](https://infra.spec.whatwg.org/#string-length). The [optional script](../examples/tag.js) compares `value.length` with the same limits.

```sh
./build/srvr-browser examples/tag.html
./build/srvr-script-preview examples tag.html
ctest --test-dir build -R '^(length.*|script_length_window|script_controls|post|installed_consumer)$' --output-on-failure
./build/test_button_paint examples/tag.html --sweep
```

- [Parsing](../tests/test_length_html.c) accepts an HTML nonnegative integer prefix, keeps the first attribute and saturates very large positive bounds at `INT_MAX`. An absent or invalid bound reports −1.
- [Validation](../tests/test_length.c) distinguishes author defaults, edits, blur, composition and accessibility replacement. It checks canceled invalid events, bypass flags and encoded bytes. The [provider test](../tests/test_post.c) blocks both length errors before direct POST and accepts the corrected value.
- The [viewer test](../tests/test_length_window.c) corrects two fields after resizing and verifies `tag=OWL&place=East`. The [script preview](../tests/test_script_length_window.c) counts committed input, keeps the count steady during composition and accepts the corrected tag with an empty place.

Eighteen focused checks passed in the Debug viewer build, including the installed consumer and the renderer protocol regression. The tag report passed 6,253 layouts in each of four builds. Cocoa and dummy window checks passed in both viewers. The Core Text build drew the emoji in the scripted length test. The atlas-only build used its replacement glyph and still counted the original value correctly.

Thirteen Mac configurations recorded **1,576 passed, 0 failed and 3 skipped**, including 187 renderer and thirteen installed consumer checks. Only `appkit_input` skipped because the test window could not gain foreground focus. Forty-two ASan/UBSan checks each passed three consecutive runs. Thirteen clients reported zero leaked bytes. Both transports matched the 77 archived frames and agreed on seven tag views.

### Single-choice menus

The [sky conditions page](../examples/conditions.html) puts a labelled select between a text field and a checkbox. It includes one disabled option and a separate disabled select.

```sh
./build/srvr-browser examples/conditions.html
ctest --test-dir build --output-on-failure -R 'html|choice|events|field|checkbox'
mkdir -p build/review
./build/test_choice_window examples/conditions.html build/review
./build-core/test_choice_paint examples/conditions.html --sweep
```

- The parser accepts up to 32 direct [option elements](https://html.spec.whatwg.org/multipage/form-elements.html#the-option-element) per select. A new option can close the previous one. A missing or empty label falls back to the text with ASCII whitespace collapsed. Missing values use the same text. An explicit empty value stays empty. For a single [select](https://html.spec.whatwg.org/multipage/form-elements.html#the-select-element), the last marked option wins, even when disabled. Otherwise the first enabled option wins. With no match there is no selection. The [parser tests](../tests/test_html.c) include malformed labels, duplicate attributes, disabled options and the 32/33 boundary.
- The [control tests](../tests/test_choice.c) cover label and select click cancellation, event propagation, hidden and disabled controls, reentry rejection, keyboard order and selection after a responsive style change. Only committing a different enabled index emits `input` then `change`. Opening the menu, moving the highlight or cancelling it leaves the current value alone. The engine keeps the complete strings and returns the selected index to the embedder.
- The collapsed control uses the same sizing and focus border as a text field. The [offscreen checks](../tests/test_choice_paint.c) compare selected pixels, the chevron area, clipping at two densities and hit testing. Options stay out of page text and search.
- The [SrvrUI popup](https://github.com/PaulMDemers/SrvrUI/blob/7ddcbd3/src/popup.c) uses a 32-row snapshot with [39 bytes per label](https://github.com/PaulMDemers/SrvrUI/blob/7ddcbd3/include/srvros/desktop_menu.h) before the terminator. The viewer shortens that display copy on a UTF-8 boundary. Row IDs preserve the original index even for duplicate labels. The popup initially highlights the current enabled choice, or the first enabled option if necessary. The toolkit's `commands` and `command_ui` tests also passed.

The [window test](../tests/test_choice_window.c) used synthetic events on Cocoa. At 800 × 600 it opened the menu by keyboard and label, skipped a disabled row, cancelled and confirmed choices, then dismissed the popup without activating the field underneath. Tab transferred focus to the checkbox. Window focus loss, zoom and resize cancelled the popup. At 320 × 160 and 110% zoom, the menu scrolled independently of the 622px page at offset 279. Clicking its final row changed the selection. A separate case compared Japanese row pixels and selected Tokyo. Captures confirmed the checkmark stays on the old choice until confirmation.

The first review showed a clipped final glyph in the collapsed select and a faint arrow at intermediate zoom. The [label fitter](../src/core/ellipsis.c) now measures the prefix and ellipsis together, using composed character boundaries where the provider supplies them. The viewer reserves a separate area for the arrow. Both atlas sizes include the ellipsis glyph. The Mac popup uses Core Text for visible rows outside atlas coverage, preserving the toolkit's row clipping, disabled color and checkmark. The closed control and native fallback row each use a bounded 516-byte display buffer. These display limits leave option values intact.

The select sweep retained a changed choice, focus, selection and page text through 6,253 layouts at 320–800 logical pixels and all 13 zoom levels on both SDL-free Release and ASan/UBSan. The logbook, checklist and four reading pages passed their Release sweeps again.

| macOS arm64 configuration | Loopback HTTPS enabled | Offline |
| --- | ---: | ---: |
| Debug viewer | 53/53 | 50/50 |
| ASan/UBSan viewer | 53/53 | 50/50 |
| SDL-free Release with atlas | 35/35 | 33/33 |
| Release viewer with atlas only | Unchecked | 47/47 |
| SDL-free Release with Mac fonts | Unchecked | 35/35 |

Targeted tests passed again in all eight builds, including a final paint rerun after handling small ellipsis buffers. The 10,000-byte label case matched the expected shortened pixels at both backing densities.

M6 remains open. Multiple selects and list boxes with size greater than one are hidden. Option groups, native accessibility, physical input and other platforms remain unverified or unsupported. The popup uses the host font size while the collapsed control zooms with the page.

### Submit buttons and form encoding

The [field report](../examples/report.html) combines a location, a single-choice cloud cover menu, a checkbox and a submit button. The local viewer shows the method and encoded byte count in its own strip below the viewport. Escape restores the full page height. Only the in-memory test observer reads the encoded values in the window check.

```sh
./build/srvr-browser examples/report.html
ctest --test-dir build --output-on-failure -R 'html|form|button_paint|submit'
mkdir -p build/review
./build/test_submit_window examples/report.html build/review
./build-core/test_button_paint examples/report.html --sweep
```

- The [parser](../src/html/html.c) supports `button` with absent, empty or submit type, and `input type=submit`. Button text collapses whitespace. The input uses its value or the default caption “Submit”. Disabled controls are drawn and skipped during Tab traversal.
- The [event tests](../tests/test_submit.c) cover label forwarding, click cancellation, a separate cancellable [submit event](https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#form-submission-algorithm), and reentry guards. For [implicit submission](https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#implicit-submission) this subset requires a visible enabled first submitter. A disabled or hidden first button prevents Enter from choosing another.
- The [encoder tests](../tests/test_form.c) check the [form entry list](https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#constructing-the-entry-list) with repeated names, CSS-hidden fields, checked boxes, enabled selected options and only the activated submitter. Unnamed or disabled controls are skipped. [URL encoding](https://url.spec.whatwg.org/#application/x-www-form-urlencoded-serializing) uses UTF-8, CRLF normalization, plus signs for spaces and uppercase percent escapes. Both GET and POST can be previewed. Unsupported methods, encodings, targets and overrides on associated controls fail the size query.
- The [paint tests](../tests/test_button_paint.c) cover focus, press feedback, disabled colors, zoom, clipping, CSS width caps and a 10,000-byte caption at both backing densities. The caption stays out of page selection and Find.

The [window check](../tests/test_submit_window.c) used synthetic SDL events on Cocoa at 2× density. It entered “Lake 東京”, cancelled a composition, used Enter in the field, changed the select to Overcast and ticked Moon visible. The preview showed a 67-byte POST body. The test checked the full encoding at the submit event. Key repeat, focus loss during a press, dragging off the button, event cancellation and an unsupported encoding were also exercised.

The first capture showed a top-aligned status. Centering the label and tightening spacing kept the method, byte count and Escape hint readable at 320 × 260 and 110% zoom. Dismissing on pointer release keeps the viewport stable during a click at the bottom of a long page. The button remained in view when the strip appeared.

The report passed all 6,253 width and zoom combinations with the SDL-free Release atlas and with ASan/UBSan. The conditions, logbook, checklist and four reading pages also passed their Release sweeps.

| macOS arm64 configuration | Loopback HTTPS enabled | Offline |
| --- | ---: | ---: |
| Debug viewer | 57/57 | 54/54 |
| ASan/UBSan viewer | 57/57 | 54/54 |
| SDL-free Release with atlas | 38/38 | 36/36 |
| Release viewer with atlas only | Unchecked | 51/51 |
| SDL-free Release with Mac fonts | Unchecked | 38/38 |

The extended window check passed again in all five viewer builds, including a directory-site preview that left the page and navigation history unchanged.

M6 remains open. Form encoding covers the implemented controls and nearest enclosing form only. Explicit form association, multiple selections, multipart data and file upload are unsupported. The next section covers the supported subset of constraint validation. Physical input methods, assistive behavior and other operating systems remain unverified.

### Required fields

Open [Sky report](../examples/required.html) and preview the empty form. The viewer moves focus to the first missing answer. Enter Cedar Point, choose Clear, check the confirmation box and try again. The offline preview shows a 54-byte POST. The same example exercises pointer, keyboard and accessibility actions.

```sh
./build/srvr-browser examples/required.html
ctest --test-dir build -R '^(required_html|validation|validation_window|script_controls|script_submit|script_window_errors|post)$' --output-on-failure
ctest --test-dir build-https -R '^(https_post_window|https_transport)$' --output-on-failure
./build/test_button_paint examples/required.html --sweep
```

- [HTML validation](https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#constraint-validation) runs after the click and before submit. The [parser](../tests/test_required_html.c) recognizes boolean attributes by presence. The [core tests](../tests/test_validation.c) cover unchecked boxes, empty text, whitespace, missing selections and an empty [placeholder option](https://html.spec.whatwg.org/multipage/form-elements.html#placeholder-label-option). A later option with an empty value can be a valid choice. Disabled controls are skipped. An enabled unnamed field can block submission.
- Each missing control receives a non-bubbling `invalid` event. The [listener test](../tests/test_script_submit.c) verifies cancellation and removal. The [script window](../tests/test_script_window_errors.c) substitutes a custom message, then submits after correction. The script host can read `required`, `noValidate` and `formNoValidate`. It does not implement property setters, the ValidityState object or validity methods.
- The [window test](../tests/test_validation_window.c) checks the editing session, scroll position and notices at 320×480 and 110% zoom. It also reveals a field above the viewport and handles a required field hidden by CSS. The [AppKit bridge](../apps/viewer/appkit_element.m) reports the required attribute from the live control and rejects stale handles.
- The [direct site test](../tests/test_post.c) verifies refusal before a request is queued and the separate draft path with `formnovalidate`. The [loopback window](../tests/test_post_window.c) tries an empty report, corrects it and presses Enter twice. The [server](../tests/https_server.py) requires exactly one POST with the expected body before returning the receipt through a 303 redirect.

These checks cover controls in the nearest enclosing form. Explicit `form=` associations remain unsupported. An inner control with an override can still trigger validation for the enclosing form, whose encoder rejects that override. Other constraints such as pattern and length checks remain open.

**Mac results.** Both report pages passed 6,253 layout and zoom combinations each in three configurations. The dummy and Cocoa drivers agreed on all six validation captures with both font backends. Both drivers also completed the loopback test with the corrected POST. The child and XPC hosts retained all 58 earlier frames and produced identical pixels for the new form at six viewport and scroll settings.

Thirteen configurations recorded **1,449 passes, 0 failures and 3 skips**. The locked desktop skipped only AppKit input. The ASan/UBSan runs repeated 25 offline checks and six loopback-enabled checks three times each. Five clients reported zero bytes leaked. The AppKit checks use programmatic accessibility calls. Human VoiceOver qualification remains open.

### Controlled form submission

The optional loopback viewer sends a field report to a temporary HTTPS server on this Mac. The single-file viewer and directory viewer continue to show only an offline preview. The [server fixture](../tests/https_server.py) serves the same report with a **Send report** button, checks the body and directs the browser to a receipt. It keeps request counts in memory without logging form contents.

```sh
cmake --build build-https --parallel 4
ctest --test-dir build-https --output-on-failure -R 'post|https|submit'
mkdir -p build/review
python3 tests/https_server.py --check-posts ./build-https/test_post_window build/review
python3 tests/https_server.py --viewer ./build-https/srvr-browser /form
```

Use the [loopback build settings](../README.md#try-the-loopback-https-site). The host grants one origin at `https://127.0.0.1:PORT`. In this profile an explicit, nonempty POST action must resolve on that origin without a query or fragment. The body is limited to 65,536 bytes of URL-encoded data. Other methods, encodings and overrides remain unavailable for transport.

The endpoint must send [303 See Other](https://www.rfc-editor.org/rfc/rfc9110.html#section-15.4.4) with a valid same-origin receipt location. The viewer fetches that page with GET. The site rejects a redirect back to the original form path, including a later redirect to it. The current history implementation treats neighboring entries with identical paths as the same document. This restriction keeps Back from confusing a receipt and the original form. Direct 200 replies to POST and redirects such as 307 that would preserve POST are outside this profile.

| Check | Observed behavior |
| --- | --- |
| [Site policy](../tests/test_post.c) | A snapshot survived edits and was readable until cancellation returned. Cancellation released its memory. Exact-limit and one-byte-over tests passed. A missing memory budget, foreign action or receipt, replaced document, hidden button, busy site or event reentry queued no new request. |
| [Transport](../tests/test_https_transport.c) | The adapter supplied an explicit length to [libcurl](https://curl.se/libcurl/c/CURLOPT_POSTFIELDS.html), including zero for an empty form. POST used a [fresh connection](https://curl.se/libcurl/c/CURLOPT_FRESH_CONNECT.html) with HTTP/1.1. A slow POST timed out with the edited values intact. |
| [Window](../tests/test_post_window.c) | Enter in the field sent the default report. Keyboard edits sent “Lake 東京”, Overcast and Moon visible. The pointer path used the text field, popup, checkbox and submit button. A cancelled event and repeated activation during loading produced no additional requests. |
| Recovery | The server counted exactly one each of the default, edited, rejected, slow and empty submissions in each integration run. Back, Forward, Reload and a later GET Retry did not repeat them. Stop and rejection retained edits until an explicit Reload fetched the form with its initial values. |

The Cocoa run used synthetic SDL events at 2× density. Capture review led to vertically centering the toolbar message and keeping **Delivery unknown** intact at 320 × 260. At 800 × 600 the viewer also displayed the reason. A stopped request can have reached the server before cancellation. The viewer offers Reload for the current page and never automatically retries a POST. This test establishes the behavior of the controlled fixture and client, without a guarantee of exactly-once processing by a general server.

A separate check of the interactive fixture accepted a custom report containing spaces, punctuation and accented text, rejected a body missing required fields and omitted submitted text from the replies.

| macOS arm64 configuration | Loopback HTTPS enabled | Offline |
| --- | ---: | ---: |
| Debug viewer | 59/59 | 55/55 |
| ASan/UBSan viewer | 59/59 | 55/55 |
| SDL-free Release with atlas | 39/39 | 37/37 |
| Release viewer with atlas only | Unchecked | 52/52 |
| SDL-free Release with Mac fonts | Unchecked | 39/39 |

The offline field report passed its 6,253-layout sweep in the SDL-free Release and sanitizer builds. Only the enabled viewer linked libcurl. The Mac runs cover the test origin and supported controls. They leave general remote browsing, physical input method testing and other operating systems unqualified.

### Portable page accessibility

The [inspector](../examples/inspect.c) runs against the standalone SrvrUI atlas without a window. The [public API](../include/srvr_browser/accessibility.h) uses a subset of the [HTML accessibility mappings](https://www.w3.org/TR/html-aam-1.0/). The [SrvrUI semantic query](https://github.com/PaulMDemers/SrvrUI/blob/7ddcbd3/include/srvros/desk_semantics.h) covers native toolkit controls. The browser supplies its own document order, geometry and roles for page content.

```sh
./build/inspect_page examples/report.html 320
ctest --test-dir build -R 'accessibility|inspect_page' --output-on-failure
mkdir -p build/review
./build/test_accessibility_window examples/report.html build/review
./build-core/test_button_paint examples/report.html --sweep
```

- The first entry is the document. It is followed by headings with levels, static text, links, images, checkboxes, single-line fields, single-choice menus and buttons in tree order. The field report at 320 pixels exposes nine entries. The **Viewing spot** field has focus and edit actions. **Cloud cover** also supports opening the picker and choosing by index.
- Names use the first decoded `aria-label` when nonblank, otherwise the document title, visible associated labels, caption, descendant text or image alternative as applicable. Blank image alternatives are omitted unless another name is supplied. Text contributing to a named control, link or heading is grouped with its owner. A partially visible text node contributes its whole string. The bounds include only visible fragments after document clipping, before scrolling.
- The [core tests](../tests/test_accessibility.c) cover multiple labels, split words, line breaks, image pixels and fallback text, disabled options, stale and foreign handles, cancelled activation, reentry, invalid UTF-8, allocation failure, recovery and responsive visibility. The [command-line check](../tests/check_inspect.cmake) verifies report names and actions, omission of field and menu values, and invalid widths.
- The [viewer test](../tests/test_accessibility_window.c) drove the host action API directly with a 2× Cocoa window. It cancelled an SDL composition, entered “Lake 東京”, opened the popup, selected Overcast, checked Moon visible and previewed the resulting 67-byte report. Cancelling submission suppressed the preview. At 320 × 240 and 110% zoom, focus revealed the original button at scroll offset 316. A new document rejected the previous field handle.

The Mac verification included an independent C++17 translation unit using the public header. The inspector escaped terminal controls and returned exit code 3 for a missing file and a 1,048,577-byte input. The normal viewer remained free of libcurl.

| macOS arm64 configuration | Loopback HTTPS enabled | Offline |
| --- | ---: | ---: |
| Debug viewer | 62/62 | 58/58 |
| ASan/UBSan viewer | 62/62 | 58/58 |
| SDL-free Release with atlas | 41/41 | 39/39 |
| Release viewer with atlas only | Unchecked | 55/55 |
| SDL-free Release with Mac fonts | Unchecked | 41/41 |

All four form examples passed the geometry and accessibility sweep in SDL-free Release and under ASan/UBSan. The four reading pages passed in SDL-free Release. Each sweep covered 6,253 layouts per page across widths 320 through 800 and all 13 zoom settings. These checks sample the exposed roles and bounds alongside rendered content. General ARIA roles, `aria-labelledby`, `aria-hidden`, overlap detection and native assistive technology remain outside this check.

### Mac accessibility experiments

A small Mac experiment used [SDL window properties](https://wiki.libsdl.org/SDL3/SDL_GetWindowProperties) to obtain a hidden Cocoa window and attached an [NSAccessibilityElement](https://developer.apple.com/documentation/appkit/nsaccessibilityelement) to its content view. The window exposed the group, the view returned the button for a hit inside its frame and a direct press reached its handler. The unflipped view still reported itself as the focused element after setting focus on the child. The bridge must verify focus routing separately. This experiment used the native APIs directly. It did not exercise VoiceOver or install a bridge in the browser.

A second experiment made a transparent child view the first responder. The native window then reported the button as focused, but starting SDL text input moved the responder to SDL's translator and the window lost that accessibility focus. Stopping text input did not restore it. Keep the SDL responder chain intact.

The promising alternative is to [wrap an existing Cocoa window with SDL](https://wiki.libsdl.org/SDL3/SDL_CreateWindowWithProperties). A small window subclass returned its focused accessibility child and otherwise used the standard window behavior. The content view exposed a group with one child. Window hit testing found the button, and the window kept reporting it as focused while SDL started and stopped text input. Surface updates succeeded before and after resizing from 320 × 260 to 560 × 280 logical pixels, with 640 × 520 and 1120 × 560 backing surfaces. Retest window lifetime, real input and presentation with the actual viewer before choosing this path as a default. Keep the portable API independent of AppKit and preserve the SDL dummy driver for automated checks.

A visible wrapped window took its title and minimum content size from SDL. Resizing to 560 × 280 gave identical SDL and Cocoa content dimensions. Calling `performClose:` produced one SDL close request and left the window visible until the host destroyed its SDL wrapper and closed the retained window. Set `releasedWhenClosed` to false when retaining this window under ARC.

The [AppKit custom control guide](https://developer.apple.com/library/archive/documentation/Accessibility/Conceptual/AccessibilityMacOSX/ImplementingAccessibilityforCustomControls.html) describes parent-relative frames, selector permissions and change notifications for controls drawn without views. Keep read-only elements read-only, and restrict advertised setters and press actions to the matching enabled control. The local SDK marks `NSAccessibilityHeadingRole` and `NSAccessibilityHeadingLevelAttribute` as macOS 26 additions. Preserve a readable text fallback for earlier SDKs and systems.

The button's `accessibilityFrameInParentSpace` matched the view's local rectangle on this unflipped Cocoa content view. Moving the hidden window twice updated the screen frame automatically. After a resize we recalculated the local rectangle using the new content height. Both view and window hit tests found the same child at all five checks, including the intermediate position before retargeting. The old screen point stopped hitting the button after the move. Convert document coordinates to points using the page frame, vertical scroll offset and SrvrUI coordinate scale before flipping the Y axis.

The idle [viewer loop](../apps/viewer/main.c) can block in [SDL_WaitEvent](https://wiki.libsdl.org/SDL3/SDL_WaitEvent). A native action must wake it so changes appear without waiting for another keystroke. A main-queue callback scheduled for 50 ms used [SDL_PushEvent](https://wiki.libsdl.org/SDL3/SDL_PushEvent) with a registered event type. The hidden-window probe received that event in 51 ms with a one-second wait timeout.

### Mac page accessibility

The [opt-in Cocoa configuration](../README.md#try-the-mac-accessibility-bridge) uses a wrapped window and a custom content view. The engine, default SDL viewer and non-Cocoa drivers keep their existing build paths. This configuration requires an interactive desktop to run the native checks. Each opens a window and closes it on completion.

```sh
ctest --test-dir build-appkit -R '^appkit' --output-on-failure
./build-appkit/srvr-browser --site examples/site index.html
./build-appkit/srvr-browser examples/report.html
```

- The [report check](../tests/test_appkit.m) verifies the native group label, control roles, selector permissions, stable identity and UTF-8 field editing. Embedded NULs and oversized edits leave the field intact. The popup row frame is compared to the SrvrUI row in screen coordinates. A closed row rejects a second press. An idle SDL wait must wake for a native checkbox action. The submission result appears in the group as **Offline preview  POST  67 bytes**.
- Moving the window carries its child frames along. At 320 × 240, focusing the button and then the field reveals each control and updates the visible subset. The first run exposed a timing gap. A resize before presentation had discarded the portable index, so focus returned an error and left the button offscreen. Resolving the handle against a freshly prepared index fixed that case.
- The [site check](../tests/test_appkit_site.m) starts at 320 × 280 with the link below the viewport. Focus reveals it below the 44-point toolbar. AppKit initially hit the enclosing heading at the center of the link. The content view now gives an overlapping actionable link priority. The test checks both view and window hits and repeats the journey through **The long way around** and Back. A retained link must reject another press immediately after navigation, including before the next frame. A retained child must also reject requests after the viewer closes.
- The [keyboard check](../tests/test_appkit_input.m) sends in-process Cocoa key events through the application. It checks that the SDL translator delivers text to the field while the accessibility focus remains on it. Tab moves to **Cloud cover**, Space opens the menu and Escape closes it. An inactive desktop can prevent the window from becoming key. The test waits up to 1.5 seconds for focus and reports a skip in that case.

The keyboard test initially ran intermittently. A visible window could remain outside the foreground after `makeKeyAndOrderFront:`. The field had an SDL text session but received zero key events. Requesting focus with `SDL_RaiseWindow` and waiting for `SDL_SyncWindow` delivered one key and one text event for the same input. With that fix the final runs below had no skips. All three native tests also passed three consecutive runs in Debug.

| macOS arm64 build | Passed |
| --- | ---: |
| AppKit Debug, offline | 61/61 |
| AppKit Release, offline, atlas only | 58/58 |
| AppKit ASan/UBSan with controlled HTTPS | 65/65 |
| Default SDL Debug, offline | 58/58 |
| SDL Debug with controlled HTTPS | 62/62 |
| SDL-free Release, offline | 39/39 |

The wrapped viewer produced byte-identical 2× captures for the report, preview and scrolled narrow page compared with ordinary SDL creation. The controlled server's POST accounting also passed in a real Cocoa window under ASan/UBSan. Four of seven POST captures were identical. The remaining differences were confined to physical rows 29 through 51 in the address bar, where the loopback port changes. No page pixels differed. The existing site, choice and submission window checks also passed on Cocoa under ASan/UBSan, including the deliberate missing image, popup scrolling, multilingual labels and submission cancellation.

### Accessible field ranges and submission

The [range API](../include/srvr_browser/view.h) takes ordered UTF-8 byte offsets on scalar boundaries. The [AppKit element](../apps/viewer/appkit_element.m) translates the committed selection to UTF-16, orders a reversed selection for native clients and rejects edits that split composed characters. Fields have one selection. The bridge exposes its range, text, caret, line number and character count. Read-only metadata and multiple selection setters are unavailable.

- The [core check](../tests/test_field.c) covers hidden, disabled and clipped fields, horizontal scrolling, invalid boundaries, composition and a three-pixel caret at 300% zoom. The [paint check](../tests/test_field_paint.c) compares the returned range against the actual selection background and caret at 1× and 2× density, including a reversed selection and a clipped long selection. The logbook sweep passed all 6,253 width and zoom combinations in SDL-free Release and ASan/UBSan.
- The [native check](../tests/test_appkit_text.m) edits a string containing an emoji, a CJK character and a decomposed accent. It checks screen points against the measured character frames. An over-capacity replacement keeps the pending composition and original selection. Replacing the selection with 星 commits once and clears the composition. A blank visible editor returns a zero-length visible range. A stale field returns no text. Screen positions and visible ranges are unavailable during composition.
- The first partial-character test forced a one-pixel scroll with the caret at the start. The editor correctly kept that caret visible, undoing the artificial offset. The revised check varies the prefix of a long field and verifies that the last partially visible character can be located by its screen position.
- The [native submission check](../tests/test_appkit_post.m) uses AppKit to select and replace the field with “Lake 東京”, choose Overcast, check Moon visible and press **Send report**. Two further presses during loading are rejected. The [server](../tests/https_server.py) requires exactly one matching encoded POST and zero other submissions. The test reads the receipt and follows **Return to report** through AppKit. The new field shows the initial value and the retired field exposes no text. The strict fixture also rejected a run with no submission and returned a usage error for conflicting count modes.

To repeat the integrated tests with the installed standalone toolkit, run these commands from the browser repository.

```sh
cmake -S . -B build-appkit-san -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/install" \
  -DSB_ENABLE_APPKIT=ON -DSB_ENABLE_LOOPBACK=ON -DSB_SANITIZE=ON
cmake --build build-appkit-san --parallel 4
ctest --test-dir build-appkit-san --output-on-failure
./build-appkit-san/test_field_paint examples/logbook.html --sweep
```

| macOS arm64 configuration | Controlled HTTPS | Offline |
| --- | ---: | ---: |
| AppKit Debug | Unchecked | 62/62 |
| AppKit ASan/UBSan | 67/67 | Unchecked |
| AppKit Release with atlas | Unchecked | 59/59 |
| Ordinary SDL Debug | 62/62 | 58/58 |
| Ordinary SDL ASan/UBSan | 62/62 | 58/58 |
| Ordinary SDL Release with atlas | Unchecked | 55/55 |
| SDL-free Release with atlas | 41/41 | 39/39 |
| SDL-free Release with Mac fonts | Unchecked | 41/41 |

All eleven configurations completed without skips. The new AppKit text and submission tests also passed three consecutive runs under ASan/UBSan. The public header compiled independently under C++17. The inspector still links only the system library in the ordinary and AppKit Debug builds. A separate offline AppKit Release build with Core Text and `BUILD_TESTING=OFF` linked without libcurl and passed the command-line file error checks.

**Remaining Mac work.** These are in-process checks. VoiceOver speech, navigation and notification delivery to a separate assistive process remain unverified. The bridge stays opt-in. Physical input methods, site toolbar and Find accessibility, extended ARIA support, general pointer capture and other host adapters remain open. No accessibility settings were changed.

## M7 progress

### Standalone script evaluation

The [first interpreter checkpoint](#first-interpreter-checkpoint) passed on macOS arm64 with Apple Clang 21. The [example](../examples/observation.js) prints `number: 27`. The [supported language and budgets](architecture.md#standalone-script-evaluation) describe the limits of this result. The evaluator exposes no host objects. Its only callback polls for cancellation.

- The [C tests](../tests/test_script.c) cover precedence, primitive conversion, declaration and error order, isolation between runs, exact limits, cancellation with a nested call, 4,000 additions, the 128-level depth ceiling and 128 distinct names sharing a bucket. A review found that sizing the program could mask a malformed declaration with a later lexer error. The sizing pass now defers lexical diagnostics to parsing. Regression cases identify byte 8 in `let a = ; @` and byte 11 in `let a; let a; @`.
- The [runner tests](../tests/check_script.cmake) exercise typed outputs, input failures and the 65,536-byte limit. Standalone Release and Debug with ASan/UBSan each passed 2/2. A separate 100,000-input sanitizer run varied token streams, altered source bytes and tightened limits. All returned within the supplied step and heap budgets with offsets in range. The public header passed a C++17 compile check.
- All 192 [differential cases](../tests/compare_script.mjs) matched Node 24.18.0 in fresh strict contexts. A leading `void 0;` keeps the strict directive from affecting empty script results. The comparison checks error categories and uses `Object.is` for values, including negative zero and NaN. A separate run of 2,000 generated programs with nested arithmetic, comparisons, unary operators and assignments also matched. This checkpoint used local programs only.

Repeat the [Release walkthrough](../README.md#evaluate-a-local-script) first, then run the sanitizer and differential checks.

```sh
cmake -S . -B build-script -DSB_SCRIPT_ONLY=ON -DCMAKE_BUILD_TYPE=Debug -DSB_SANITIZE=ON
cmake --build build-script --parallel 4
ctest --test-dir build-script --output-on-failure
node tests/compare_script.mjs ./build-script-release/sb-script
```

The standalone runner links only the system library on the Mac. Symbol checks found no `sb_script` entries in the ordinary Debug browser or its core archive. The AppKit Release viewer also passed this check with `BUILD_TESTING=OFF`. The [HTML tests](../tests/test_html.c) still discard scripts, including an unterminated script. With both interpreter tests included, all eleven browser configurations passed without skips against standalone SrvrUI `7ddcbd3`.

| macOS arm64 configuration | Controlled HTTPS | Offline |
| --- | ---: | ---: |
| AppKit Debug | Unchecked | 64/64 |
| AppKit ASan/UBSan | 69/69 | Unchecked |
| AppKit Release with atlas | Unchecked | 61/61 |
| Ordinary SDL Debug | 64/64 | 60/60 |
| Ordinary SDL ASan/UBSan | 64/64 | 60/60 |
| Ordinary SDL Release with atlas | Unchecked | 57/57 |
| SDL-free Release with atlas | 43/43 | 41/41 |
| SDL-free Release with Mac fonts | Unchecked | 43/43 |

### Control flow and block scopes

Run `./build-script-release/sb-script examples/observations-loop.js` after the [standalone build](../README.md#evaluate-a-local-script). The [observing loop](../examples/observations-loop.js) declares a fresh local constant on every iteration. Three clear hours count twice and two others count once, giving `number: 8`.

The compiler validates all branches, tracks combined statement and expression depth and charges steps on every loop path. The evaluator supports unlabeled [break](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-break-statement) and [continue](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-continue-statement) in the innermost loop. [Logical operators](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-binary-logical-operators) and [conditional expressions](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-conditional-operator) skip evaluation of unused operands. For example, `0 ?? missing;` returns zero, but `0 || missing;` raises a reference error.

The following reference cases were checked in Node 24.18.0 against the [block](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-block), [conditional](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-if-statement) and [while](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-while-statement) semantics.

| Source | Expected | Behavior |
| --- | --- | --- |
| `1; {}` | 1 | Empty block leaves the preceding value intact |
| `1; if (true) {}` | undefined | Empty branch replaces the preceding value |
| `if (true) if (false) 1; else 2;` | 2 | The nearest conditional owns the else clause |
| `if (false) {let a; let a;}` | SyntaxError | Validate declarations even in a skipped branch |
| `let n=1; {n; let n=2;}` | ReferenceError | Inner binding shadows the outer one from block entry |
| `1; while (false) 2;` | undefined | Zero iterations |
| `let i=0; while (i<3) {let x=i; i=i+1; x;}` | 2 | Last iteration value |
| `let i=0; while (i<2) {if (i===1) x; let x=i; i=i+1;}` | ReferenceError | Recreate uninitialized bindings every iteration |

#### Control flow verification

- The [C tests](../tests/test_script.c) confirm scoped reads and writes, uninitialized bindings on reentry, closest-loop jumps, declaration errors in skipped branches, short-circuit side effects, precedence, and exact depth and step limits. Release and ASan/UBSan accepted 127 nested blocks, conditionals, loops or ternaries around a final expression and rejected 128. Flat chains of 128 logical operators still evaluated. One iteration and nine iterations of the same loop structure used equal heap space. An infinite empty loop stopped at a 100-step cap and also stopped when its cancellation callback observed 50 steps. A loop with only `continue;` stopped at its cap. Subsequent calls ran successfully. The [CLI test](../tests/check_script.cmake) checks that runaway execution produces only a diagnostic.
- Release and ASan/UBSan each passed 3/3 standalone tests. The sanitizer build also passed three consecutive repeats and a separate 100,000-input run of token streams and mutated loop bodies with varying limits. All 271 [fixed cases](../tests/compare_script.mjs) and a separate 3,000 generated programs with expressions, assignments, branching and finite loops matched Node 24.18.0. The runner still links only the system library and the C++17 header check passed.
- Four unchanged files from [Test262 revision 3bdf15a](https://github.com/tc39/test262/tree/3bdf15a6e251c469fea90cc613486b84272785a7/test/language/statements) exercise global `let` and `const` reads in a preceding statement and in the declaration’s own initializer. The local [let](../third_party/test262/test/language/statements/let) and [const](../third_party/test262/test/language/statements/const) files and [license](../third_party/test262/LICENSE) matched the pinned upstream bytes. The [offline check](../tests/check_script_tdz.cmake) requires the runtime error metadata, a nonzero exit, no value and the exact uninitialized-binding diagnostic at the read. All four matched. Trial copies with CRLF endings passed. Changing the failure to an unknown identifier or the metadata to a parse error failed as intended.
- These are four local regressions using upstream inputs. The [Test262 execution requirements](https://github.com/tc39/test262/blob/3bdf15a6e251c469fea90cc613486b84272785a7/INTERPRETING.md) include harness bindings and multiple execution modes. The interpreter currently uses its own strict subset without that harness. Full Test262 qualification remains open.

To repeat both comparisons, use the Release runner. The generated mode uses seed `0x7229`. Each program runs in a fresh context with a timeout. The deterministic generator includes malformed expressions as well as value and runtime-error cases.

```sh
node tests/compare_script.mjs ./build-script-release/sb-script
node tests/compare_script.mjs ./build-script-release/sb-script --generated
```

The updated Mac matrix passed without skips, including the new `script_tdz` check. The ordinary Debug viewer, browser core archive and AppKit Release viewer with tests disabled remained free of script symbols.

| macOS arm64 configuration | Controlled HTTPS | Offline |
| --- | ---: | ---: |
| AppKit Debug | Unchecked | 65/65 |
| AppKit ASan/UBSan | 70/70 | Unchecked |
| AppKit Release with atlas | Unchecked | 62/62 |
| Ordinary SDL Debug | 65/65 | 61/61 |
| Ordinary SDL ASan/UBSan | 65/65 | 61/61 |
| Ordinary SDL Release with atlas | Unchecked | 58/58 |
| SDL-free Release with atlas | 44/44 | 42/42 |
| SDL-free Release with Mac fonts | Unchecked | 44/44 |

### Named functions and calls

The [standalone runner](../README.md#evaluate-a-local-script) now accepts [function declarations](https://tc39.es/ecma262/multipage/ecmascript-language-functions-and-classes.html#sec-function-definitions) directly in the script, calls with positional arguments and explicit [returns](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-return-statement). Run `./build-script-release/sb-script examples/observations-function.js` to see the [score calculation](../examples/observations-function.js) return `number: 12`. Function values can pass through variables, parameters and return values. The [language boundary](architecture.md#standalone-script-evaluation) describes the supported operations and lifetime.

Use the [global declaration](https://tc39.es/ecma262/multipage/ecmascript-language-scripts-and-modules.html#sec-globaldeclarationinstantiation), [function environment](https://tc39.es/ecma262/multipage/ordinary-and-exotic-objects-behaviours.html#sec-functiondeclarationinstantiation) and [call evaluation](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-evaluatecall) rules. A fresh strict Node 24.18.0 context gave the following reference results.

| Source | Expected | Behavior |
| --- | --- | --- |
| `double(6); function double(x) { return x*2; }` | 12 | Declarations are available before their source position |
| `function f(x) { x+1; } f(3);` | undefined | Falling through the body |
| `function f(a,b) { return b; } f(3);` | undefined | Missing argument |
| `function f(x) { let x=0; return x; } f(1);` | SyntaxError | Conflicting parameter and lexical declaration |
| `function f(x) { return x; } let n=0; f(n=n+1,n=n+1); n;` | 2 | Extra arguments still run |
| `let x=1; function read() { return x; } {let x=9; read();}` | 1 | Use the declaration’s lexical environment |
| `function sum(n) { let a=n; if (n<=0) return 0; return a+sum(n-1); } sum(10);` | 55 | Calls preserve local values and partial expressions |
| `let f=0; f(missing);` | ReferenceError | Argument evaluation precedes the callable check |
| `let f=0; f(42);` | TypeError | The callee is a number |

#### Function verification

- The [compiler](../src/script/compiler.c) validates the entire body, including unreachable statements. The [interpreter](../src/script/execute.c) uses heap frames for arguments, local bindings, operands and the caller’s continuation. Tests exercise direct and mutual recursion, early returns from loops, callee replacement during argument evaluation, global and local shadowing, duplicate names, missing arguments, function identity and preservation of the caller’s completion.
- The [API checks](../tests/test_script.c) and [runner checks](../tests/check_script.cmake) passed in Release and under ASan/UBSan. Both configurations passed 3/3 standalone checks including the pinned declaration tests. The sanitizer suite also passed three consecutive repeats. An independent C++17 consumer linked the script-only Release archive with `BUILD_TESTING=OFF` and called a function returning 42. The minimal runner linked only the Mac system library.
- In a separate sanitizer check, an explicitly raised call limit allowed 4,096 simultaneous frames. The recursive calculation returned 4,095 in 57,353 steps with 853,480 peak heap bytes. A limit of 4,095 stopped the same program. A smaller recursive sum succeeded at its 3,968-byte peak and stopped at every smaller byte limit from zero. These sizes are specific to this Mac build. The Mac `leaks` tool reported zero leaked bytes for both the Release API checks and the recursive sweep.
- An additional 100,000-input sanitizer run mixed token sequences and modified function programs with varying call, work and memory limits. Diagnostics stayed within the supplied source and no run exceeded the configured work or heap limit. Both Release and ASan/UBSan matched all 306 fixed cases in the [Node comparison](../tests/compare_script.mjs). Release also matched the same 3,000 seeded programs used for control flow. A separate 1,800 generated function programs with recursion, aliases and callbacks also matched Node 24.18.0.
- All eleven configurations in the [control flow matrix](#control-flow-verification) passed again with the same counts and no skips. The ordinary Debug and AppKit Release viewers and the core archive still had no script symbols. Browser integration, closures, general objects and exceptions remain open.

### Strings and text ownership

Run `./build-script-release/sb-script examples/observations-message.js` to compose a [French observation label](../examples/observations-message.js) in a function. The [interpreter](architecture.md#standalone-script-evaluation) now distinguishes byte offsets in UTF-8 input from UTF-16 string lengths. Identifiers remain ASCII. The reference cases use the [String type](https://tc39.es/ecma262/multipage/ecmascript-data-types-and-values.html#sec-ecmascript-language-types-string-type), [literal grammar](https://tc39.es/ecma262/multipage/ecmascript-language-lexical-grammar.html#sec-literals-string-literals), [addition](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-applystringornumericbinaryoperator) and [comparison](https://tc39.es/ecma262/multipage/abstract-operations.html#sec-islessthan) rules.

The first mixed comparisons disagreed with Node on `"2" < 10`, `"0" >= false` and `null < "1"`. All three now return true. Numeric operators and mixed comparisons follow [StringToNumber](https://tc39.es/ecma262/multipage/abstract-operations.html#sec-stringtonumber) for the supported primitives. Concatenation still rejects fractional and out-of-safe-range finite numbers.

| Fresh strict Node 24.18.0 case | Expected | Behavior |
| --- | --- | --- |
| `function f(name){return 'Hi ' + name;} f('東京');` | `"Hi 東京"` | Return non-ASCII text |
| `let x=''; function f(y){x=y+'!';} f('Hi'); x;` | `"Hi!"` | Preserve a string assigned in another frame |
| `'🌙'.length;` | 2 | Count UTF-16 code units |
| `'🌙' === '\uD83C\uDF19';` | true | A literal and an escaped pair match |
| `'a\0b'.length;` | 3 | Embedded NUL |
| `'\uD800'.length;` | 1 | Preserve a lone surrogate |
| `'a\u0301' === 'á';` | false | No implicit normalization |
| `'🌙' < '\uE000';` | true | Order by code unit |
| `'Count ' + 2 + 3;` | `"Count 23"` | Addition associates to the left |
| `'Count ' + (2+3);` | `"Count 5"` | Numeric addition before concatenation |

#### String verification

- The standalone Release and ASan/UBSan builds passed 3/3 checks each, including [API ownership](../tests/test_script.c), [CLI escaping](../tests/check_script.cmake) and the pinned declaration cases. The sanitizer suite passed three repeats. A C++17 consumer linked the minimal Release library, read all five units of `Hi 東京` and disposed the result twice.
- Release and ASan/UBSan matched Node 24.18.0 on all 396 [fixed cases](../tests/compare_script.mjs). Release also matched 3,000 seeded programs and a separate 2,400 generated Unicode, number conversion and lifetime cases.
- A local sanitizer sweep of a function returning text used 7,992 peak bytes and 286 steps. Every smaller heap and work limit stopped execution. Cancellation at each of 516 polls left no partial result. A doubling loop hit the memory limit, and 100,000 mutated inputs completed under sanitizers. Mac `leaks` reported zero leaked bytes for the Release API and sweep runs.
- Holding a concatenation until block reentry needlessly retained 8,208 bytes in a two-block test on this Mac. Releasing locals on exit reduced the peak from 22,104 to 13,896 bytes. Break and continue variants now peak at 14,184 and 15,008 bytes. The API suite enforces a 20,000-byte cap for these cases.
- All eleven [browser configurations](#control-flow-verification) passed again with the same counts and no skips. Symbol checks confirmed that the core and both checked viewers still exclude the interpreter.

### Plain objects and collection

Run `./build-script-release/sb-script examples/observations-object.js`. The [example](../examples/observations-object.js) changes a count through an alias and passes the original object to a function. It prints `string: "Night 3"`. The supported operations are [object initializers](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-object-initializer) with named data properties, [dot access](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-property-accessors) and [assignment](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-assignment-operators). The [object implementation](../src/script/object.c) preserves identity across aliases, calls and returns. It checks own properties only and compares long names in bounded chunks. A successful object completion exposes an opaque tag to the caller. See [computed property access](#computed-property-access) for bracket syntax. Arrays, prototypes, methods and `__proto__` remain outside this subset.

The [collector](architecture.md#standalone-script-evaluation) runs when the next interpreter allocation would exceed the budget. It can release unreachable cycles without a recursive traversal. One-shot evaluation frees the remaining objects when the run ends. A persistent realm retains its graph across calls and releases it at destruction.

| Fresh strict Node 24.18.0 case | Expected |
| --- | --- |
| `let entry={title:'Night',count:2}; let alias=entry; alias.count=alias.count+1; entry.title+' '+entry.count;` | `"Night 3"` |
| `let x={a:1,a:2}; x.a;` | 2 |
| `let x={}; x.self=x; x.self===x;` | true |
| `let x={}; x.missing;` | undefined |
| `let a={}; let b=a; a.x=(a={}); b.x===a;` | true |
| `null.x=missing;` | ReferenceError |
| `null.x;` | TypeError |

#### Object verification

- [API tests](../tests/test_script.c) cover nested objects, duplicate keys, order of evaluation, self-references, mutual cycles and property names that differ after 80 bytes. Under a 24 KiB cap, a loop discarded 500 cycles while preserving a global graph, a local object and an argument held only on the caller’s stack. The equivalent retained chain stopped at the memory limit.
- A separate ASan/UBSan run kept a 20,001-object cycle alive while creating and discarding another 40,000 cycles. With an increased step budget and a 2,560,000-byte heap cap, traversal returned to the original head. The original test started at the tail and compared against the wrong node. Node reproduced the same false result. Starting at the head and following all 20,001 links returned to the head in both interpreters.
- Release and ASan/UBSan matched all 429 fixed [Node comparisons](../tests/compare_script.mjs) at this checkpoint. Release also matched 3,200 generated object cases covering key lengths, aliasing, call order, recursion and mutation. The eleven browser configurations passed 637 checks with no skips.

### Explicit exceptions

Run `./build-script-release/sb-script examples/observations-catch.js`. A [report function](../examples/observations-catch.js) throws an object and its caller catches it, printing `string: "No observations yet"`. Reference semantics come from the [throw statement](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-throw-statement) and [try statement](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-try-statement).

The [compiler](../src/script/compiler.c) records a handler on each protected block. The [interpreter](../src/script/execute.c) restores the receiving scope and passes the thrown value to a mutable catch binding. A handler can throw again to an enclosing one. An explicit throw without a handler reports `UncaughtException` at the throw keyword. Catch parameters are required. Runtime errors were terminal at this checkpoint. The next increment adds handlers for supported reference and type errors. There is still no `finally`.

#### Exception verification

- Both standalone builds passed 3/3 checks, including the [runner cases](../tests/check_script.cmake) and the pinned declaration inputs. ASan/UBSan passed three consecutive repeats. Release and sanitizer builds matched all 444 fixed cases under Node 24.18.0. Release also matched 3,000 seeded control flow cases, 2,400 generated exception cases and reruns of the 3,200 object and 2,400 string cases. The fixed and control flow cases are in the repository. The other generators were local verification tools.
- A local sanitizer run passed a thrown object back through 4,096 calls with an explicitly raised call limit. It returned the string `ok0` in 94,236 steps with 1,754,058 peak bytes. A separate program threw a cyclic object during argument evaluation and rethrew a string. We swept every heap cap from 0 to 16,846 bytes. The first successful cap was 8,504 bytes. At 12,675 bytes the program used 1,475 steps. Every smaller step limit and cancellation at each of 1,741 polls stopped without a partial result. The [API suite](../tests/test_script.c) also repeats a smaller cyclic throw and rethrow at every cancellation point. These figures are specific to this Mac build.
- Another 100,000 mutated inputs ran under ASan/UBSan with varying limits. Mac `leaks` reported zero leaked bytes in the Release API and sweep checks. A C++17 consumer linked the minimal library, inspected an opaque object completion, caught a thrown object, verified the uncaught status and checked binding isolation across calls.
- All eleven [browser configurations](#control-flow-verification) passed 637 checks with no skips. Symbol inspection confirmed the core, ordinary viewer and AppKit Release viewer still exclude script execution. Standalone SrvrUI remained at `7ddcbd3`. HTML scripts remain inert and VoiceOver qualification is still pending.

### Catchable runtime errors

Run `./build-script-release/sb-script examples/observations-error.js`. The [example](../examples/observations-error.js) catches a missing binding and prints `string: "Cannot show report: ReferenceError"`. Supported [runtime exceptions](architecture.md#standalone-script-evaluation) now follow the [native error categories](https://tc39.es/ecma262/multipage/fundamental-objects.html#sec-native-error-types-used-in-this-standard). Each caught error is a fresh plain object with a readable, writable `name` and `message`. The interpreter preserves the original status, byte offset and message for uncaught runtime errors. Parsing errors, resource limits, cancellation and unsupported operations stay outside script control.

| Fresh strict Node 24.18.0 case | Expected |
| --- | --- |
| `try { missing; } catch(e) { e.name; }` | `"ReferenceError"` |
| `try { x; let x; } catch(e) { e.name; }` | `"ReferenceError"` |
| `try { const x=0; x=1; } catch(e) { e.name; }` | `"TypeError"` |
| `function f(){return null.x;} try { 2+f(); } catch(e) { e.name; }` | `"TypeError"` |
| `try { null.x=missing; } catch(e) { e.name; }` | `"ReferenceError"` |
| `try { (1)(missing); } catch(e) { e.name; }` | `"ReferenceError"` |
| `try { try { null.x; } catch(e) { throw e; } } catch(outer) { outer.name; }` | `"TypeError"` |
| `let first; try { missing; } catch(e) { first=e; } try { missing; } catch(e) { first===e; }` | false |

#### Runtime error verification

- The [C tests](../tests/test_script.c) exercise nested rethrows, mutation, side effects, failed error allocation, cancellation, collection under pressure and unchanged uncaught diagnostics. A first test assumed every cap below the ordinary peak of 1,868 bytes must fail. A cap of 1,840 bytes succeeded in 43 steps instead of 37 because the collector could drop the error while publishing its name. The test now checks the full returned string or a clean limit at each cap. A separate case keeps the error reachable and confirms failure one byte below peak.
- The standalone Release and ASan/UBSan runners matched all 460 fixed [strict Node comparisons](../tests/compare_script.mjs). Release also matched 3,000 seeded control flow programs and separate local runs of 1,800 runtime error, 2,400 throw, 3,200 object and 2,400 string programs. These comparisons cover the declared subset. Full ECMAScript conformance remains untested.
- A local sanitizer sweep caught a reference error after cyclic allocation and rethrew text. Every step cap below the required 1,491 steps at a 13,177-byte budget and cancellation at every one of 1,775 polls stopped without publishing a result. A type error from 4,096 frames reached the outer handler with the call limit raised to 4,096. Another 100,000 mutated inputs completed under sanitizers. The Mac `leaks` checks reported zero leaked bytes for the Release sweep and API tests.

### Persistent realms and view events

The [realm API](../include/srvr_browser/script.h) owns one compiled script and its [global environment](https://tc39.es/ecma262/multipage/executable-code-and-execution-contexts.html#sec-code-realms). [Initialization](https://tc39.es/ecma262/multipage/ecmascript-language-scripts-and-modules.html#sec-runtime-semantics-scriptevaluation) runs once. Calls resolve the current value of a named script-level binding. A failed or interrupted call leaves earlier writes intact. See [ownership and reentry](architecture.md#persistent-realms).

Run the [embedding example](../examples/script_realm.c) and the [event test](../tests/test_script_events.c) after the [standalone](../README.md#evaluate-a-local-script) and browser builds.

```sh
./build-script-release/script_realm
ctest --test-dir build-script-release -R '^script_realm' --output-on-failure
ctest --test-dir build -R '^script_events$' --output-on-failure
```

The example prints `A 1`, `A 2`, `B 1`. The test host uses the existing [view observer](../src/core/events.c) to invoke script functions at the checkbox target. It maps a false return to cancellation. The first click leaves the checkbox clear. After a reflow, the second checks it and produces click, input and change in order. The host unregisters the observer before replacing the document. The [updated test](#read-only-document-binding) also checks the retired realm before destroying it. A new checkbox that reuses the same node number cannot trigger the retired callback. A fresh realm starts from the first click again.

The test host supplies a separate source and handles replacement explicitly. No script in HTML runs. The host API currently calls zero-argument functions by name. It does not capture a function reference for later listener delivery.

#### Realm verification

- Release and ASan/UBSan passed 5/5 standalone checks each. The sanitizer suite passed three repeats. The [realm tests](../tests/test_realm.c) cover overwritten source buffers, isolation, rebinding, empty initialization, return values after destruction, interrupted calls, reentry rejection, independent nested execution and repeated string publication without accumulating output bytes.
- A separate local Node 24.18.0 comparison interleaved 2,560 calls in 128 scenarios with two independent contexts per scenario. Every result and error category matched. A C++17 consumer linked the minimal library with testing disabled and incremented a persistent counter 1,000 times.
- A separate sanitizer check swept every heap cap from zero to 21,176 bytes. The first successful creation used a cap of 12,072 bytes. The first successful callback used 12,608. At a 16,892-byte cap, allocation pressure raised the callback work from 1,336 to 1,441 steps. Cancelling at every one of its 1,441 polls and retrying on the same realm succeeded each time. Cancelling at each of 436 initialization polls left no realm. In a further 100 cycles, each uncaught throw, memory failure and step limit was followed by a successful read and another callback. Mac `leaks` reported zero leaked bytes for the Release realm tests and sweep. These figures are local to this Mac.
- The eleven [browser configurations](#control-flow-verification) each gained three tests and passed **670 checks with no skips**. Symbol checks confirmed that the core archive, ordinary viewer and AppKit Release viewer still exclude the interpreter. Standalone SrvrUI and SrvrOS were unchanged. VoiceOver qualification remains open.

### Read-only document binding

Use the [test build instructions](../README.md#update-a-local-document-from-a-script) to exercise the [DOM API](../include/srvr_browser/script_dom.h). The [event host](../tests/test_script_events.c) loads a [local HTML page](../examples/script-events.html) and passes separate source to `sb_script_dom_create`. At each click the script sees `status|quiet night|Clear sky hidden|true`. The final flag checks that the stored element and a fresh lookup refer to the same object. The hidden span contributes text even though the reader cannot see it. The embedded script stays inert.

The [binding](../src/dom/document.c) implements a subset of [ID lookup](https://dom.spec.whatwg.org/#dom-nonelementparentnode-getelementbyid), [class reflection](https://dom.spec.whatwg.org/#dom-element-classname) and [text content](https://dom.spec.whatwg.org/#dom-node-textcontent). It reads parsed nodes directly. The fragment finder decodes URLs and layout can hide or collapse text, so neither is suitable here. See [document lifetime and DOM reads](architecture.md#document-lifetime-and-dom-reads) for supported syntax, costs and teardown.

#### Document binding verification

- The [DOM tests](../tests/test_script_dom.c) cover tree order with duplicate IDs, root lookup, missing and empty IDs, literal percent sequences, non-BMP characters, decoded entities, whitespace, hidden descendants, rejected writes and detached calls. Wrappers survive collection pressure, reflow, zoom and a failed load. Several realms can share a page. Retiring it invalidates them even when the replacement has identical IDs and node indices.
- A separate local C11 check exercised every heap cap from zero through 5,344 bytes with Release and ASan/UBSan. It tried cancellation, successful replacement and view destruction independently at each of 202 initialization polls and 74 callback polls. Cancelled calls could retry. Retired bindings rejected further calls. Mac `leaks` found zero leaked bytes in the Release sweep, DOM, event and realm tests. A C++17 consumer verified string results after both view and realm destruction.
- The eleven [browser configurations](#control-flow-verification) passed **681 checks with no skips**. The two binding tests also passed three sanitizer repeats. The core archive, ordinary viewer and AppKit Release viewer still have no interpreter symbols. Standalone SrvrUI and SrvrOS were unchanged.
- Standalone Release and ASan/UBSan each passed 5/5 tests and the 460 fixed Node comparisons. The additional Release comparisons passed 12,800 generated one-shot cases and 2,560 persistent calls across 128 scenarios. VoiceOver qualification remains open.

### Staged document updates

The [event test](../tests/test_script_events.c) now changes the [report paragraph](../examples/script-events.html) when the checkbox fires `change`. The first click is cancelled. The next click is accepted, followed by `input` and `change`. The script sees the staged values while the view still displays “Pending”. After the host calls `sb_script_dom_flush`, “Accepted observation” appears at 40 pixels and moves the checkbox down. The test checks selection, Find, accessible text and checkbox state after the update. Identity survives reflow and a replacement document starts with a fresh realm.

The [DOM text setter](https://dom.spec.whatwg.org/#dom-node-textcontent) replaces children with literal text and removes them for the empty string. [Class reflection](https://dom.spec.whatwg.org/#dom-element-classname) preserves whitespace. The [current implementation](architecture.md#staged-document-updates) supports up to 32 distinct `p`, `div` or `span` elements per batch. Only text writes require an original single text child. Elements inside buttons, selects and options are excluded. The host must publish changes explicitly. No script in markup runs.

#### Update verification

- Run the [binding tests](../README.md#update-a-local-document-from-a-script). The [offscreen test](../tests/test_script_paint.c) uses SrvrUI hit testing and the portable atlas. It compares every pixel with independently loaded static pages before publication, after publication at 180 pixels wide and after resizing to 130 pixels. Inspection of both saved frames confirmed that “Pending” on a pale background becomes larger white “Accepted” text on green, with the checked box below it.
- The [mutation tests](../tests/test_script_mutation.c) check cross-realm isolation, staged ancestor reads, empty text and refill, literal markup, surrogate pairs, invalid strings, polling, navigation and rollback. They alternate 100 commits with a 512 KiB view budget and a 256 KiB interpreter budget. Three rebuilds that exceed the 64-command limit leave the previous text intact.
- Separate local Release and ASan/UBSan checks swept all interpreter heap caps from zero through 8,395 bytes. Each of 287 initialization polls and 95 callback polls was interrupted independently by cancellation, navigation and view destruction. Cancelled callbacks left the old page intact and could retry. The earlier read-only sweep also passed again.
- A second local check published an update before the first layout, then varied the view memory cap with an active selection, focused checkbox and prepared accessibility index. All 6,878 failing caps from 32,336 to 39,213 bytes preserved the old page, selection, focus, checkbox state, accessibility data and memory usage. At 39,214 bytes the update succeeded. All 2,092 attempts to reenter from measurement callbacks were rejected. These counts describe this Mac and fixture.
- The eleven [browser configurations](#control-flow-verification) passed **703 checks with no skips**. The four DOM tests passed three sanitizer repeats. Mac `leaks` reported zero leaked bytes for the Release binding tests and both update sweeps. A C++17 consumer verified the new flush API, including rejection after view destruction. Symbol checks still exclude script from the core archive and both checked viewers.
- Standalone Release and ASan/UBSan each passed 5/5 tests and the 460 fixed Node cases. Release also matched 12,800 generated one-shot cases and 2,560 persistent calls. Standalone SrvrUI and SrvrOS remain unchanged. VoiceOver qualification remains open.

### Element event listeners

The [paint test](../tests/test_script_paint.c) now registers a `change` callback in script, then assigns zero to the original function name. The host forwards real checkbox events through [sb_script_dom_dispatch](../include/srvr_browser/script_dom.h) without looking up callback names. The captured routine still changes the text and class. The separate [named callback test](../tests/test_script_events.c) retains its own click cancellation policy.

The [implementation](../src/dom/listeners.c) follows the DOM rules for [registration](https://dom.spec.whatwg.org/#dom-eventtarget-addeventlistener), [removal](https://dom.spec.whatwg.org/#dom-eventtarget-removeeventlistener) and [invocation](https://dom.spec.whatwg.org/#concept-event-listener-invoke) within the [supported subset](architecture.md#element-event-listeners). The host supplies the original at-target event. Scripts receive no event object yet.

#### Listener verification

- The [registration tests](../tests/test_script_listeners.c) cover duplicates, aliases, nested lookups during argument evaluation, method equality, detached calls, delivery order, removal and re-registration during a callback, failed loads and replacement at the same node index. A listener returning false does not cancel a click.
- The [delivery tests](../tests/test_script_delivery.c) reject foreign events and nested entry. The registration tests also reject copied events. A throw in the first listener still permits the next two to run and publish a new paragraph. An infinite loop in the second listener instead exhausts the shared 5,000-step budget, overrides the earlier exception, drops the staged change and skips the third listener. The following click recovers.
- The before and after SrvrUI frames matched the previous named-callback renders byte for byte. The [offscreen comparison](../tests/test_script_paint.c) also passed against independently loaded static pages before and after publication and after a resize.
- Separate Release and ASan/UBSan comparisons against Node 24.18.0 `EventTarget` matched all listener traces for 200 seeded scenarios. They exercised 32,000 add and remove operations between 3,200 checkbox sequences across two targets, with 9,600 individual events. These compare registration and order. The engine’s own tests cover mutation during delivery and exception reporting.
- A local sweep exercised every heap cap from zero to 8,604 bytes. Cancellation at each of 321 setup polls and 71 delivery polls left the page usable. A separate 10,000-click run repeatedly removed and re-added the last listener under an 8,732-byte cap. Release and ASan/UBSan passed both checks. Mac `leaks` reported zero leaked bytes for the Release sweep and all six DOM tests. A C++17 host also verified callback capture, activation, publication and invalidation.
- All eleven [browser configurations](#control-flow-verification) passed **725 checks with no skips**. All six binding tests passed three sanitizer repeats. The core archive and both checked viewers still exclude interpreter symbols. Standalone Release and ASan/UBSan each passed 5/5 tests. Release again matched 460 fixed, 12,800 generated and 2,560 persistent Node comparisons. Standalone SrvrUI and SrvrOS remain unchanged. VoiceOver qualification remains open.

### Timers and microtasks

The [M7 exit scenario](#m7--run-scripted-pages-in-a-test-environment) now runs in an offscreen SrvrUI test host on this Mac. Run the [document example](../README.md#update-a-local-document-from-a-script) to save three frames. The host still supplies the [local page](../examples/script-report.html) and the [script](../examples/script-events.js) separately. It does not execute the page’s inline script.

| Host action | Script and page state |
| --- | --- |
| Load both fixtures and paint | The checkbox is clear and the report reads “Pending”. |
| Activate the checkbox and publish | The registered change listener schedules a timer. The checked box moves below a larger green “Accepted” report. |
| Advance to 24 ms | No timer fires. The report still reads “Accepted”. |
| Advance to 25 ms | The timer stages “Preparing” and queues a microtask that changes the report to “Complete”. Before publication the script sees “Complete” while the view still reads “Accepted”. |
| Publish and resize | White “Complete” text appears on blue. The resulting pixels match the static reference at both widths. |
| Schedule again and navigate before 50 ms | The old realm rejects delivery. Zero callbacks fire and the replacement matches a fresh “Pending” page. |

The implementation follows a subset of [HTML timers](https://html.spec.whatwg.org/multipage/timers-and-user-prompts.html#timers), [microtask queuing](https://html.spec.whatwg.org/multipage/timers-and-user-prompts.html#microtask-queuing) and [checkpoint processing](https://html.spec.whatwg.org/multipage/webappapis.html#perform-a-microtask-checkpoint). The [host contract](architecture.md#timers-and-microtasks) covers the explicit clock, shared budgets, publication and unsupported behavior. General script loading and ordering, full event objects, promises, closures and broad Test262 conformance remain open.

#### Timer and microtask verification

- The [timer tests](../tests/test_script_timers.c) cover capture, cancellation, deadline order, equal-deadline FIFO, one callback per pump, backward time, overflow, detached realms and nested scheduling. The seventh zero-delay timer waits four milliseconds. A throwing timer, runaway loop and successful callback run on three successive pumps without replay.
- The [microtask tests](../tests/test_script_microtasks.c) check that nested jobs run after already queued jobs and before a zero-delay timer. A producer that continually enqueues itself hits the shared step limit. The next checkpoint is empty and the realm accepts new work. The [event tests](../tests/test_script_delivery.c) confirm that a microtask queued by a throwing listener runs before the next listener.
- The [paint test](../tests/test_script_paint.c) passed pixel comparisons and hit testing at 130 and 180 pixels. All three saved frames were inspected. The first two still match the earlier listener example byte for byte. The final fixture was rerun across all eleven configurations.
- Local Release and ASan/UBSan sweeps exercised every interpreter heap cap through 10,370 bytes for timer delivery and 12,487 bytes for timers with nested microtasks. The latter interrupted each of 443 setup polls and 77 delivery polls independently with cancellation, replacement and destruction. Cancelled timers were consumed once, and the next timer could still run. Both versions completed 10,000 nested timers. Mac `leaks` found zero leaked bytes for the Release sweeps and eight binding tests.
- All eleven [browser configurations](#control-flow-verification) passed **747 checks with no skips**. The eight binding tests passed three sanitizer repeats. A C++17 consumer exercised the checkpoint and pump API. The core archive and both checked viewers remain free of interpreter symbols. Standalone Release and ASan/UBSan each passed 5/5 checks, and the earlier Node comparisons passed again. Standalone SrvrUI and SrvrOS remain unchanged. VoiceOver qualification is still open.
- Release and ASan/UBSan matched Node v24.18.0 on the execution order of 15,664 jobs across 300 seeded microtask checkpoints, including nested enqueues and reassigned callback aliases.

### Deferred local script

The [Mac test host](../apps/script/deferred.c) starts with a local directory and [an HTML entry](../examples/script-deferred.html). The page names [its script](../examples/script-events.js) before the report and checkbox exist. The parser finishes the document, the host commits it and the script registers a change listener on the checkbox. The [walkthrough](../README.md#load-a-deferred-script-from-html) saves the same three frames as the explicit-source example. The viewer and ordinary site loads keep scripting disabled.

The [host contract](architecture.md#deferred-local-script-host) specifies supported markup, path resolution, lifetime and publication. This checkpoint started with the one-script subset of [HTML deferred execution](https://html.spec.whatwg.org/multipage/parsing.html#the-end). The host performs a synchronous local read after parsing. Scheduling parallel fetches and firing document readiness events remain open.

#### Deferred script verification

- [Parser tests](../tests/test_deferred.c) exercise quoted delimiters, raw content, decoded attribute references, empty and duplicate attributes, unsupported contexts and multiple scripts. Ordinary loads and opt-in loads use the same attribute scanner.
- [Local tests](../tests/test_script_local.c) resolve a nested relative path containing both a percent escape and an HTML reference. A zero-byte cap accepts an empty file. Exact-size reads succeed and a one-byte shortfall preserves the static document. Missing files, symlinks, invalid paths, script errors and throwing initialization jobs leave readable content. A failed entry preserves the previous realm. Cancellation stops a runaway loop. Replacing the document during the pre-read poll prevents binding.
- The [offscreen test](../tests/test_script_paint.c) validates hit testing, the 24 and 25 ms deadlines, the microtask result and reflow at widths of 130 and 180 pixels. The three inspected frames matched the previous explicit-source output byte for byte. After a reload of the same entry, the old timer cannot fire and the new listener responds again.
- The [ordinary site test](../tests/test_site.c) commits the same kind of deferred markup from a single HTML request. No request for the script follows, the paragraph stays visible and the tree contains no script node.
- Release and ASan/UBSan each compared ordinary and opt-in parsing across 50,000 seeded inputs. Both modes produced identical trees, with 926 accepted script discoveries. A separate local fixture exercised every script heap cap through 5,380 bytes and 3,633 view memory caps. The latter included 1,698 failures before commit and 1,203 failed publications that preserved the static page. Cancellation, replacement and destruction were tested separately at all 226 initialization polls.
- The final eleven [browser configurations](#control-flow-verification) passed **780 checks with no skips**. Discovery, local loading and both paint paths passed three sanitizer repeats. Mac `leaks` reported zero leaked bytes for the parser, loader, deferred paint and memory sweep. The core archive and both checked viewers remain free of interpreter symbols. Standalone SrvrUI and SrvrOS remain unchanged. VoiceOver qualification is still open.

### Ordered scripts in one realm

The [two-file report](../examples/script-ordered.html) starts with “Starting”. The [first script](../examples/script-state.js) queues a microtask that looks for a function in the [later file](../examples/script-events.js). The function is still unavailable, so the microtask catches a reference error and changes the report to “Pending”. A premature declaration or a late checkpoint would display “Controls already loaded”. The second file registers the checkbox listener. The normal “Accepted” and “Complete” frames follow input and timer delivery.

The [interpreter operation](../include/srvr_browser/script.h) compiles each script separately against the existing globals. The implementation follows [script evaluation](https://tc39.es/ecma262/multipage/ecmascript-language-scripts-and-modules.html#sec-runtime-semantics-scriptevaluation) and [global declaration instantiation](https://tc39.es/ecma262/multipage/ecmascript-language-scripts-and-modules.html#sec-globaldeclarationinstantiation) within the supported language subset. The [realm contract](architecture.md#independent-scripts-in-one-realm) covers ownership, attribution, declaration conflicts and the memory cost of keeping both table versions during compilation.

The [local host](../apps/script/deferred.c) runs up to eight deferred classic scripts in [document order](https://html.spec.whatwg.org/multipage/parsing.html#the-end). Each runs under its own step budget, followed by a separate microtask checkpoint. Files share a cumulative source limit, the realm’s declaration and token limits and one heap budget. The host validates the markup list before reading scripts and checks the document identity before each read. Its first error stops setup and drops all staged writes. This deliberately differs from a general browser’s error recovery.

A Node v24.18.0 reference run across 15 independent contexts and 40 script units established these expectations. The standalone API allows the caller to continue after an error.

| First script | Second script | Expected behavior |
| --- | --- | --- |
| `function read(){return later();} read();` | `function later(){return 3;} read();` | The first call raises a reference error. A host that continues gets 3 from the second call. |
| `let n=1;` | `n=2; let n=3;` | The second declaration conflicts before its assignment. A later read still returns 1. |
| `let n=1;` | `n=2; throw 'x';` | The second script throws during execution. A later read returns 2. |
| `function f(){return 3;} let old=f; f='changed';` | `function f(){return 5;} old()+f();` | The old function remains callable and the new declaration replaces the global function. The result is 8. |
| `let n=0; function bump(){n=n+1;} queueMicrotask(bump);` | `n;` | A checkpoint between the scripts makes the result 1. |

#### Ordered script verification

- [Standalone tests](../tests/test_units.c) cover later declarations, lexical conflicts, reassigned functions, object-key lifetime, empty scripts, file boundaries, byte offsets, nested exceptions, cancellation, reentry, aggregate limits and recovery. Release and ASan/UBSan each passed 6/6 standalone checks. Both matched Node v24.18.0 for 8,000 separate evaluations in 320 seeded sequences. The larger comparison used a local generator.
- The [document test](../tests/test_script_units.c) captures a listener and timer, redeclares their function and verifies that the old callbacks still run. It checks a throw from each file, a rejected evaluation while a microtask is pending, reads across a checkpoint and retirement on navigation.
- The [discovery](../tests/test_deferred.c) and [local load](../tests/test_script_local.c) tests cover repeated paths, eight accepted tags and a rejected ninth, mixed supported and unsupported markup, cumulative byte limits, a missing second file and unpublished writes after a second-file failure.
- The [offscreen test](../tests/test_script_paint.c) produced the same “Pending”, “Accepted” and “Complete” pixels for two scripts, one script and explicitly supplied source. All three ordered frames were inspected. Release and ASan/UBSan each matched the ordinary parser’s tree on 50,000 seeded inputs, with 1,059 accepted script lists.
- A standalone sweep checked every heap cap through 26,617 bytes. Interruption at each of 2,121 polls distinguished 200 cancellations before declaration installation from 1,921 after it. All 83 interruption points in a malformed addition preserved the previous callable. A three-file local sweep exercised every heap cap through 23,128 bytes, 3,633 view memory caps and cancellation, replacement or destruction at each of 755 polls. Release and ASan/UBSan agreed.
- All eleven [browser configurations](#control-flow-verification) passed **813 checks with no skips**. The seven focused tests and six standalone checks passed three sanitizer repeats. Mac `leaks` found zero leaked bytes in the five focused Release binaries and both sweeps. A C++17 consumer verified cross-file calls and exceptions against the minimal Release archive. The core archive and both checked viewers remain free of interpreter symbols.
- Release again matched Node for 460 fixed cases, 12,800 generated programs and 2,560 persistent calls. Release and ASan/UBSan matched the earlier 9,600 events and 15,664 microtasks. VoiceOver qualification remains open. SrvrUI and SrvrOS remain unchanged.

### Listener event objects and cancellation

The [offscreen walkthrough](../README.md#cancel-an-action-from-javascript) uses two pages. A [click listener](../examples/script-cancel.js) sees the proposed checkbox state, prevents the first activation and permits the second. A [submit listener](../examples/script-submit.js) checks the activating button and a checkbox. The form changes from “Pending” to “Confirm observation” and finally “Ready to record”. The accepted body is `moon=yes&action=record` for `/observations`. No data leaves the test host.

The [event contract](architecture.md#element-event-listeners) covers the shared argument, lifetime and cancellation flags. It implements a subset of [DOM listener delivery](https://dom.spec.whatwg.org/#concept-event-listener-invoke) and [HTML form submission](https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#form-submission-algorithm). The observer must return the flags collected by [sb_script_dom_dispatch_with_flags](../include/srvr_browser/script_dom.h). A false return from a registered listener has no effect. Script delivery is still at the target only.

- The [event tests](../tests/test_script_event_object.c) check identity, checked state, noncancelable input and change, cancellation from a microtask, exceptions, interrupted delivery, detached methods and navigation. Allocation loops force collection under a 64 KiB heap and exercise the gaps between callbacks and the receiver of a method whose argument clears the last script reference. The [submit tests](../tests/test_script_submit.c) distinguish a canceled click from a canceled submit and encode only the accepted submitter.
- A 1,200-step limit exposed increasing wrapper lookup costs. Before the fix, discarded events exhausted the budget after 225 completed activations. Collection now runs before the next event allocation after 32 allocations. Release and ASan/UBSan completed 50,000 canceled clicks each in one realm with a peak of 239 steps and 11,551 bytes. A 1,000-click regression runs in CTest.
- The [checkbox frames](../tests/test_script_paint.c) matched the previous reference images byte for byte. The [form test](../tests/test_script_submit_paint.c) hit-tests controls after reflow, checks text and status colors, and verifies the encoded body. All six frames were inspected. The form test passed again in all configurations after adjusting the spacing below the status.
- All eleven [browser configurations](#control-flow-verification) passed **857 checks with no skips**. Eleven focused tests passed three sanitizer repeats. Mac `leaks` reported zero leaked bytes in eight Release tests and the listener budget sweep. The core archive and both checked viewers still contain no interpreter symbols. SrvrUI and SrvrOS remain unchanged.
- Standalone Release and ASan/UBSan passed 6/6 each. Both matched Node for 8,000 separate evaluations, and the two browser builds matched 9,600 events and 15,664 microtasks. Release also matched 460 fixed cases, 12,800 generated programs and 2,560 persistent calls. A listener sweep exercised 321 setup polls, 71 delivery polls and 10,000 events on both builds.

### Do-while loops

A [do-while loop](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-do-while-statement) runs its body before the first condition check. A `continue` still evaluates the condition and a `break` skips it. This interpreter requires an explicit semicolon after the closing parenthesis. The [tests](../tests/test_script.c) cover nested loops, block scopes, condition side effects, return, throw and the execution limit.

### Classic for loops

The [observing loop](../examples/observations-loop.js) counts five hours using `for (let hour = 0; hour < 5; hour++)`. The [compiler](../src/script/compiler.c) supports expression or lexical initializers, multiple header bindings, comma-separated expressions in the header and omitted clauses. [Loop tests](../tests/test_script.c) exercise nested loops, header scope, early reads, step limits and the [update step after continue](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-for-statement). The interpreter reuses lexical storage across iterations because it does not yet expose closures over loop variables. `for…in`, `for…of` and `var` remain unsupported.

### Update expressions

The [observing loop](../examples/observations-loop.js) advances with `hour++`. The [update operators](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-update-expressions) evaluate a dot receiver once, convert the old primitive value to a number and store the increment or decrement. For `let x = '4'; let previous = x++;`, the binding becomes 5 and `previous` is the number 4.

[Tests](../tests/test_script_unary.c) cover signed changes, line breaks, constant and missing bindings, caught errors and repeated evaluations in one realm. A conditional result cannot itself be updated. A property of the chosen object can be, as in `(test ? a : b).x++`. General automatic semicolon insertion, object-to-primitive conversion and BigInt remain unsupported.

### Logical assignment

The interpreter supports [logical assignment](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-assignment-operators) on names and dot properties. `&&=` assigns for a truthy old value, `||=` for a falsy one and `??=` for null or undefined. A skipped assignment returns the old value without evaluating the right side or attempting a write. The [interpreter tests](../tests/test_script.c) cover constants, missing names, receiver rebinding, chained assignments and allocation while the original receiver is reachable only from the stack.

### Exponentiation

The [power operator](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-exp-operator) groups from the right. For example, `2 ** 3 ** 2` yields 512. The compiler accepts `(-2) ** 2` and `2 ** -2`, while `-2 ** 2` raises a syntax error. The assignment form `**=` supports names and dot properties and evaluates a property receiver once. The [tests](../tests/test_script.c) cover numeric strings, signed zero, NaN, infinities, updates and invalid bases. Fractional exponents can be computed with division. Decimal fractions in source and BigInt remain unsupported.

### Arithmetic compound assignment

The [exposure timer](../examples/script-exposure.js) uses `remaining -= 1` in its scheduled callback. The [observing log](../examples/script-report-form.js) writes the target name and appends the sky condition with `report.textContent += ...`. The [window checks](../tests/test_script_report_window.c) verify the combined result before and after editing and changing the menu.

- [Interpreter checks](../tests/test_script.c) cover the original five arithmetic assignment operators, nested assignments, string addition, receiver identity, side effects, runtime errors and allocation during a property update. A 24 KiB budget exercises collection while the only reference to the receiver is on the operand stack.
- An early sizing change counted instructions toward the token limit across files. The [realm checks](../tests/test_units.c) now put the compound operator in either the first or second file and hit the same eleven-token boundary. The next expression must fail at that limit.
- The [Node comparison](../tests/compare_script.mjs) includes signed zero, unexecuted branches, mutation during evaluation and errors. These tests target the implemented expression subset. [Bitwise assignments](#bitwise-operators) use the same evaluation order.

Release and ASan/UBSan each passed all nine standalone tests and matched Node on 591 fixed and 3,000 seeded programs. A separate local Release comparison exercised all five operators with 18 values on each side. All 1,620 cases matched.

### Unary operators and anonymous callbacks

The [ordered example](../examples/script-state.js) now schedules an anonymous microtask that checks for a later declaration with `typeof reportText`. The [offline form](../examples/script-submit.js) checks the document and event APIs, registers an anonymous submit callback and uses `return void event.preventDefault()` after staging the validation message. Both walkthroughs still produce the same pixels. Run the [standalone evaluator checks](../README.md#evaluate-a-local-script), [ordered example](../README.md#load-a-deferred-script-from-html) and [form example](../README.md#cancel-an-action-from-javascript) to repeat them.

The [language notes](architecture.md#standalone-script-evaluation) describe name resolution, evaluation order and the scope restriction. Anonymous function expressions are supported in the script’s global lexical scope. Their bodies have parameters and local variables and can read and write live globals. Creating a function inside another function or inside a block still fails at compile time. Those forms would require retaining lexical environments. The interpreter also lacks prototypes, general function properties, constructors, `this` and the implicit `arguments` object.

- [Unary tests](../tests/test_script_unary.c) cover missing names with parentheses, reads before initialization, exceptions, operand effects and a binding introduced by a later script. A 24 KiB realm can interrupt a loop over discarded cycles and run it twice more. [Function tests](../tests/test_script_functions.c) cover operand stack isolation, control flow, aliasing, recursion limits, old functions and rejected additional scripts. [Callback tests](../tests/test_script_callbacks.c) register two anonymous listeners created at one source location, remove only one, run jobs and a timer across scripts and reject a stale event after replacement.
- The [pinned expressions](../third_party/test262/test/language/expressions) add four `typeof` cases and one `void` case to the four [earlier cases](#control-flow-and-block-scopes). All five new files matched [revision 3bdf15a](https://github.com/tc39/test262/tree/3bdf15a6e251c469fea90cc613486b84272785a7/test/language/expressions) byte for byte. The [offline check](../tests/check_script_unary.cmake) verifies hashes and assertion counts. Its adapter checks string equality and catches reference errors by name. It does not implement constructor identity or multiple execution modes. Trial runs rejected an altered file, inverted comparison, missing count increment, missing throw and wrong error class. The remaining 12 direct `typeof` and 8 direct `void` files require additional language or built-in support. They are outside this selection.
- The Release runner matched Node 24.18.0 on 562 [fixed comparisons](../tests/compare_script.mjs) and 12,800 generated cases. A further local run of 2,516 unary and function combinations initially found 83 mismatches. Every one came from a missing field on a primitive or script function. Such reads previously terminated execution. They now yield undefined under the existing own-property model. Script function `.length` reports declared arity. Chaining another read still throws on undefined. The same 2,516 cases then matched with zero differences.
- A Release and sanitizer sweep with anonymous callbacks checked every standalone heap cap through 27,415 bytes and all 2,144 interruption points during a second evaluation. All 99 interruptions of a malformed addition preserved the earlier callable. A separate three-file local sweep checked every script heap cap through 25,633 bytes, 3,633 view memory caps and 830 setup and load polls. The final property read change was verified with the comparisons, C tests and full matrix.
- Eleven [browser configurations](#control-flow-verification) passed **901 checks with no skips**. Fifteen focused browser tests and nine standalone tests passed three sanitizer repeats. Standalone Release and ASan/UBSan each passed 9/9. Mac `leaks` found zero leaked bytes in 11 Release tests. The two builds again matched Node on 8,000 ordered evaluations, 9,600 events and 15,664 microtasks. The minimal Release archive passed a C++17 consumer check. Both viewers and the core archive remain free of interpreter symbols. Standalone SrvrUI and SrvrOS remain unchanged. VoiceOver qualification is still open.

### Interactive script preview

The [Mac walkthrough](../README.md#run-a-scripted-page-in-a-window) opens the [exposure timer](../examples/script-exposure.html) in a separate `srvr-script-preview` window. Its [script](../examples/script-exposure.js) counts down from five, supports cancel and restart, and blocks the offline preview until the countdown completes. The same executable accepts the earlier click and form cases. The [desktop host](architecture.md#interactive-script-preview) reuses the viewer’s controls, text handling, keyboard navigation, zoom and painting. It does not create a site or network transport. The interpreter and trusted page run in the same process.

- The [clock checks](../tests/test_script_timers.c) distinguish idle, due and future work. Advancing time before input fixes the case where a click after a long idle period would schedule its callback against the last timer’s clock. A rejected clock update leaves pending timers intact.
- The [window tests](../tests/test_script_window.c) use synthetic SDL events, a controlled clock and the real display surface. They check cancellation, the 24 and 25 ms timer boundary, a 30-second idle interval, interrupted and restarted countdowns, early and successful form previews, Escape dismissal and a 150% zoom round trip. Opening the same timer in the ordinary site viewer leaves “Scripts required” visible.
- The [error and event loop tests](../tests/test_script_window_errors.c) run a real 20 ms timeout and publish its microtask before a queued quit event. An uncaught listener or timer error appears in the notice and terminal. A later timer succeeds without replaying the failed task. Closing with pending work also passed. The [CLI checks](../tests/check_script_preview.cmake) exercise usage, path and load failures and second-script diagnostics.
- All eleven Mac configurations passed **925 checks with no skips**. Fifteen focused tests passed three sanitizer repeats. Mac `leaks` reported zero leaked bytes in twelve Release tests, including both SDL window tests on the dummy driver. Symbol checks found no interpreter in any ordinary viewer or the core archive. The preview target is absent from the headless and testing-disabled builds. SrvrUI and SrvrOS remain unchanged.
- The two window tests also passed on Cocoa in Debug and sanitizer builds and with the AppKit adapter in Debug, atlas Release and sanitizer builds. The eleven Debug and sanitizer window captures matched byte for byte. Initial capture review exposed unsupported two-value padding in the example. That version used uniform padding and was inspected at 800, 520 and 320 logical pixels. The [updated example](#relative-lengths-and-background-colors) uses separate vertical and horizontal values. These checks use programmatic input. Human VoiceOver qualification remains open.

### Native window startup

With SDL 3.4.12 on this Mac, a wrapped 800 × 600 point AppKit window and SDL both reported the expected dimensions after creation and show. Calling `SDL_SetWindowMinimumSize(320, 160)` then shrank the content to the minimum, giving SrvrUI a 320 × 160 canvas and 640 × 320 backing pixels. A paired probe passed width and height to [SDL_CreateWindowWithProperties](https://wiki.libsdl.org/SDL3/SDL_CreateWindowWithProperties) as well as to AppKit. The minimum then left the window at 800 × 600 with 1600 × 1200 backing pixels. The [adapter](../apps/viewer/appkit_window.m), ordinary viewer and preview now share the requested size.

The [native check](../tests/test_appkit.m) compares native content, SDL dimensions, surface pixels, canvas, page and the field’s screen coordinates before any explicit resize. The [preview checks](../tests/script_window_helpers.h) also enforce startup dimensions before exercising user resizes. The five initial images that differed previously now match ordinary Cocoa.

### Live control values

The [observing log](../examples/script-report-form.html) reads committed text and the selected option, validates a submission and previews a local POST. Run the [Mac walkthrough](../README.md#run-a-scripted-page-in-a-window) to try it. [Control values](architecture.md#live-form-values) are read-only in the script host.

- The [binding tests](../tests/test_script_controls.c) cover IME composition, Unicode including surrogate pairs, decoded values, selected disabled options, empty lists, callback ordering, unsupported writes, navigation and interruption during conversion.
- The [window check](../tests/test_script_report_window.c) clears the target, verifies that submission is blocked, enters Mars, picks Hazy and checks the encoded body `target=Mars&sky=hazy`. A 320 × 240 capture showed the warning scrolled out of view at submission. Moving the summary above the button keeps the feedback together with the action. The narrow notice can truncate the encoded body. Widening the window reveals it.
- All eleven configurations passed **944 checks with no skips** for the sizing and form changes. Seventeen focused checks passed three sanitizer repeats. Mac `leaks` reported zero leaked bytes in fourteen Release tests. Seventeen display captures matched byte for byte across ordinary and AppKit Cocoa in Debug and sanitizer builds. The AppKit atlas build also passed both native window scenarios and the error loop.

### Native actions in the script preview

The [AppKit script test](../tests/test_appkit_script.m) edits the observing log, opens the native accessibility menu, chooses Hazy, submits the form and checks that retained controls stop responding after teardown. A second case performs a native press after 1.2 seconds without SDL input. Before the fix, the first countdown value had already expired by the next turn. AppKit can deliver the press inside an SDL wait. The [preview loop](../apps/script/preview.c) now advances the clock just before native actions and leaves timer execution and publication to the event loop.

After the clock change, **45 focused checks** passed across ordinary Debug and sanitizer builds and AppKit Debug, atlas Release and sanitizer builds. The testing-disabled AppKit viewer still builds without interpreter symbols. These tests invoke AppKit programmatically.

### Local embedding package

The [Mac walkthrough](../README.md#embed-or-test) builds the static **0.1.0** Development package and two independent applications. Use [the embedding guide](embedding.md) for component names, ownership, event handling and compatibility. The [install rules](../cmake/Install.cmake) generate package metadata with [CMake’s package helpers](https://cmake.org/cmake/help/latest/module/CMakePackageConfigHelpers.html). The [core and renderer exports](../cmake/SrvrBrowserConfig.cmake.in) can be loaded separately. Core-only clients do not need SrvrUI. No script or transport target is exported.

- The [relocation check](../tests/check_install.cmake) moves the install tree into a path containing spaces and builds the [two-view program](../examples/embed/main.c) from the installed sources. It exercises pixels, text, allowed and rejected navigation, survival after destroying the other view, reflow and reinitialization. Desktop configurations also compile the [viewer sample](../cmake/ViewerExample.cmake.in) and run its link test out of tree.
- A Release build with tests and the desktop host disabled used standalone SrvrUI `7ddcbd3` built without SDL. All three [C++17 consumer](../tests/package/smoke.cpp) modes passed against copies of the relocated packages. Dynamic dependencies showed no SDL linkage. The core test used a measurement callback, the site provider and accessibility. The other modes also linked the canvas and optional Core Text calls. A separate atlas-only Ninja Multi-Config build passed with custom library, include and data directories.
- An independent Release viewer built from a moved installation passed the dummy driver test. On Cocoa, the keyboard and the wrapped link both reached offset 690 and returned to the top. The three captures show the original page, focus highlight and lighthouse. Its executable has no interpreter, curl transport or private font adapter.
- The eleven Mac configurations ran **955 passed, 0 failed and 3 skipped**. All eleven relocated installation tests passed. Each AppKit configuration skipped `appkit_input` because the window could not gain foreground focus. The Mac session was locked and isolated retries also skipped. This check passed at the preceding checkpoint. Rerun it in an unlocked session. The other native checks passed. Both standalone interpreter suites passed 9/9.
- The README builds ran from the installed samples. The C and C++ clients each reported zero leaked bytes under Mac `leaks`. A component probe rejected an incompatible minor, a newer patch, an unknown component and required Core Text on an atlas-only prefix. Optional Core Text and the default renderer behaved as documented.

This qualifies the local development package on this Mac. Windows, Linux and SrvrOS builds remain unverified. A project license decision is still needed before external distribution. Human VoiceOver qualification remains open.

### Trusted child renderer

The [Mac command](../README.md#render-a-page-in-a-child-process) renders a local HTML file through a private child process. The [process boundary](architecture.md#renderer-process-boundary) separates application file access from page parsing and painting in this experiment. The installed library and interactive viewers are unchanged. The helper runs as the same user. No untrusted or remote content has been enabled.

- [Wire tests](../tests/test_render_wire.c) check the message bytes, identity, dimensions, lengths, scroll and color format. A [separate Python sender](../tests/check_renderer_child.py) uses fragmented writes and checks three valid frames and sixteen rejected requests, including a truncated body and extra bytes.
- [Host tests](../tests/test_renderer.c) compare every pixel against the in-process atlas at 800 × 600, 320 × 240 scrolled by 150 and 1024 × 768. An early build reported success with null pixels when spawning a directory failed. A probe reproduced the return value and verified the corrected failure status. The test keeps this case alongside stale replies, failed exits, partial frames, excessive lengths, invalid colors, timeouts before and after EOF, parser rejection, six fresh renders and descriptor and child cleanup.
- [Cancellation](../tests/test_renderer_cancel.c) interrupts blocked reads and exit waits with an independent pipe. The caller keeps the signal and last complete frame. The [queue test](../tests/test_renderer_queue.c) supersedes a five-second stall with 100 submissions using the same ID. It checks the latest size, invalid submissions, copied input, reflow, wake callbacks, recovery and teardown while a child is stalled.
- [CLI checks](../tests/check_render_cli.py) cover the exact 1 MiB boundary, regular files, dimensions, failure status and launching through a symlink from another directory. Four PPM captures were identical in Debug, headless Release and sanitizer builds. They show the wide and scrolled first page, a form and a scripted page that remains at “Scripts required”. The parent has no engine or SrvrUI symbols. Neither executable links SDL, a network transport or the interpreter.
- All six process checks passed in each of eleven Mac configurations. The four full suites and seven focused runs, including the subsequent queue checks, recorded **437 passed, 0 failed and 1 skipped**. The locked Mac could not give `appkit_input` foreground focus. The five initial tests passed three ASan/UBSan repeats. The queue passed five ASan/UBSan repeats and a separate ThreadSanitizer run against Release helpers. Mac `leaks` found zero leaked bytes in the four C test hosts.

### Read-only renderer window

The [desktop preview](../README.md#render-a-page-in-a-child-process) now renders through the [queue](../apps/renderer/queue.h). File selection, input events, status, Stop, Retry and the last complete page stay in the parent. The [window host](../apps/renderer/window.c) links SrvrUI and SDL3 without the browser core, script runtime or transport. The ordinary viewer and installed package retain their existing behavior.

- [Presentation checks](../tests/test_renderer_window.c) compare the child frame, SrvrUI canvas and a surface sample for every page pixel against an independent atlas render. They cover 800 × 600 and 320 × 240 windows, fractional wheel input, keyboard scrolling, direction changes, disabled wake events and a reflow that corrects the old end position. Cocoa used a 1600 × 1200 backing surface at startup. The dummy surface was 800 × 600.
- [Recovery checks](../tests/test_renderer_window_errors.c) exercise startup failure, timeout, crash, rejection, stale reply, Stop, Escape, Retry and closing during a post-reply stall. They compare the retained frame and visible canvas after failure. Releasing a held Stop after completion leaves the finished page alone. The [executable test](../tests/check_renderer_window.py) checks file rejection, video startup failure, a dummy-driver BMP containing the page banner and clean shutdown.
- In six one-second dummy-driver trials, 120 wheel events of two pixels each on a 300-paragraph page cancelled every intermediate render. The window now combines further movement in the same direction while letting the active render finish. The same trials showed 80–81 intermediate frames with a Debug child and 97–102 with a Release child. All six finished at 240 pixels with exact atlas output. These are local observations. The regression test checks intermediate progress and the final offset without a speed threshold.
- Eleven full Mac suites recorded **1,045 passed, 0 failed and 3 skipped**. All 90 renderer checks and all eleven installation tests passed. Only `appkit_input` skipped in the three AppKit configurations while the Mac was locked. The desktop programs were absent in all three headless builds. The two builds with testing disabled excluded the process experiment.
- After the wheel fix all 24 window checks passed again across eight desktop configurations. Both Cocoa tests passed and all three window checks passed three ASan/UBSan repetitions. ThreadSanitizer passed the fault and shutdown test. Mac `leaks` found zero leaked bytes in both dummy-driver C hosts.

### Reload and child accounting

[Reload or Command-R](../README.md#render-a-page-in-a-child-process) reads the original local path on the parent worker. The [window](../apps/renderer/window.c) commits the new bytes, frame and top position together. Stop, file errors, page rejection and failed children leave the earlier page intact. The [architecture record](architecture.md#renderer-process-boundary) covers path semantics, ownership, concurrent saves and measurement limits. The initial file read still precedes video startup. A filesystem call blocked inside the OS can delay the worker even after cancellation.

- The [file queue](../tests/test_renderer_queue_file.c) checks source ownership, read failures, supersession and shutdown. The [real window test](../tests/test_renderer_window_reload.c) changes the working directory, removes and replaces the file, and tries empty, oversized, directory, FIFO and deeply nested input. It compares each successful page with the in-process atlas and checks the committed bytes after rejection. Retry and Command-R each reset a scrolled page to the top. Resizing after another disk edit still shows the committed version.
- The [replacement test](../tests/test_renderer_window_replace.c) supersedes a stall and an unread completion. It changes the file again between a successful render and a resize. Only the previously read candidate reaches the new viewport. Escape discards a staged candidate. Cocoa and dummy runs of all four desktop C tests passed. Captures show the same scrolled content before and after file removal, followed by the updated report.
- The [stress check](../tests/test_renderer_reload_stress.c) races 20 file jobs with atomic replacement by a writer thread. It compares every returned source and pixel to one of two known pages and checks cancellation and recovery with an input 128 bytes below 1 MiB. In the headless Release run 21 children started and all 21 were reaped. Together they used 48,642 microseconds of CPU. The largest individual peak resident size was 3,768,320 bytes. These observations depend on the workload and build.
- The [measurement test](../tests/test_renderer_usage.c) checks per-child and cumulative accounting through invalid requests, failures, timeouts, cancellation and teardown. The parent collects final usage at reap. An unavailable file starts no process. All six repeated wheel trials still showed intermediate progress and exact final pixels at offset 240.
- Eleven full Mac suites recorded **1,094 passed, 0 failed and 3 skipped**. All 139 renderer and eleven installed consumer checks passed. Only `appkit_input` skipped on the locked Mac. All 14 renderer checks passed three ASan/UBSan repetitions. The file queue, stress, usage and staged replacement tests passed ThreadSanitizer with Release helpers. Mac `leaks` reported zero leaked bytes in the five new C test hosts.

### Sandboxed offscreen service

The [optional Release build](../README.md#try-the-macos-xpc-renderer) produces an offscreen CLI and a protocol test bundle on macOS. The [architecture record](architecture.md#macos-xpc-renderer) describes the local signatures, entitlement, message validation and remaining trust assumptions. Both services reuse the [same painter](../apps/renderer/paint.c) as the single-use child. No XPC dependency enters the installed library or ordinary viewer.

- The [bundle check](../tests/check_xpc_bundle.py) verified both nested services and both enclosing signatures. Each service had only the App Sandbox entitlement. Dependency and symbol checks found no SDL, curl or script runtime in the services and no engine or toolkit in the CLI parent.
- The [protocol client](../tests/test_renderer_xpc.c) read a generated build-tree marker before connecting. Its service requires a permission error opening the same file before it accepts work. The client observed a different process ID. It compared every pixel with the in-process atlas at 800 × 600, scrolled 320 × 240, maximum 1024 × 768 and the 1 MiB input boundary. The test service also delayed a reply and dropped a connection. Both failures retained the earlier pixels and a fresh connection succeeded.
- Malformed dictionaries, truncated data, invalid geometry and a page over the depth limit were rejected. The [reply tests](../tests/test_renderer_xpc_decode.c) checked stale or inconsistent metadata, field types, sizes and pixel encoding. Four PPM images from the CLI matched the single-use child byte for byte, including a form and a page whose script stayed inactive.
- Twelve full Mac suites recorded **1,175 passed, 0 failed and 3 skipped**. All 152 renderer checks and twelve installed consumer checks passed. Only `appkit_input` skipped on the locked Mac. All four XPC tests passed five consecutive runs in the SDL-free configuration and passed with the README toolkit prefix. The protocol client passed ThreadSanitizer against a Release service. Mac `leaks` found zero leaked bytes in the client and decoder test. The original child, host and CLI checks passed three ASan/UBSan repetitions.

This verifies one file denial in the protocol test service. It does not establish a general filesystem or network access policy. Both render paths remain restricted to trusted local content.

### XPC window preview

The [desktop build](../README.md#try-the-macos-xpc-renderer) adds `SrvrRenderWindow.app` and a separate window test bundle. The window uses the existing file and scrolling code. A [cancellable client](../apps/renderer/xpc/client.c) checks the borrowed pipe and one monotonic deadline through reply decoding. The [architecture record](architecture.md#macos-xpc-renderer) describes ownership and cancellation. The original window still uses single-use children. The installed API remains unchanged.

- The [window tests](../tests/test_renderer_xpc_window.c) exercise a preexisting signal, a closed pipe writer, invalid descriptors, interrupted reply waits, Stop, replacement, lost connections, recovery and closing during a delayed reply. A rejected helper path and zero child counters check the XPC transport selection. Starting the unbundled executable separately on the dummy driver showed “Renderer failed” and Retry without a page. The bundled executable showed the expected banner.
- Presentation and reload passed on both Cocoa and SDL's dummy driver. All 18 captured bitmaps matched the corresponding single-use window captures byte for byte. The Cocoa backing surface was 1600 × 1200. In three one-second dummy trials on a 300-paragraph page, the window presented all 120 two-pixel wheel updates during the trial and ended at offset 240 with exact atlas pixels. These are observations on this Mac.
- Thirteen full Mac suites recorded **1,288 passed, 0 failed and 3 skipped**. All 174 renderer checks and thirteen installed consumer checks passed. Only `appkit_input` skipped while the Mac was locked. All eight desktop XPC tests passed three repeated runs, including checks of four bundles and their nested services. The instrumented host passed ThreadSanitizer for presentation, reload and recovery against a Release service. Mac `leaks` reported zero leaked bytes for those three host runs.

**Backlog before admission control.** The service could continue working after the host stopped waiting. A local test client sent four requests with a simulated 1.3-second service delay and a 100 ms client deadline each. The following small page missed its three-second deadline as well. The old pixels remained intact. A final request with a longer deadline succeeded 5.37 seconds into the trial. Abandoned jobs delayed a later page.

### Bounded service work

The [XPC service](../apps/renderer/xpc/service.c) admits one active and one waiting job per process. New work beyond that gets an explicit busy reply. The [window](../README.md#try-the-macos-xpc-renderer) offers Retry. Disconnecting frees a waiting slot when the event arrives. Active work checks for cancellation between stages. See [ownership and limits](architecture.md#macos-xpc-renderer).

- Repeating the four abandoned requests ten times, the next page took 876–892 ms in every trial and always met its three-second deadline. The simulated delay already underway still ran to completion.
- The [admission test](../tests/test_renderer_xpc_admission.c) holds the active job, fills the waiting slot and observes the full response. Disconnecting the waiter admits a replacement. A separate run disconnects the active job and the queued page renders. Counters and peer identity check that the dropped waiter never started, the active cancellation was observed and recovery used the same process.
- [Painter checks](../tests/test_renderer_paint.c) stop at each of five checkpoints, reject without a partial frame and recover with byte-identical pixels. A local preview service rendered all six test-control IDs as ordinary pages. The [decoder tests](../tests/test_renderer_xpc_decode.c) distinguish a valid busy response from plain rejection, stale identity, false flags, extra fields and wrong types.
- With both slots full, a file reload at offset 40 retained the original document and displayed “Renderer busy”. Retry showed the new report at the top. Every page pixel in the busy capture matched the scrolled single-use renderer on Cocoa and the dummy driver. Three one-second wheel trials on the dummy driver each presented 120 updates with exact final pixels.
- ThreadSanitizer initially reported a race during pending-job cleanup when handlers relied on a serial XPC target. The installed SDK documents that ordering, but the run did not establish it. Handlers now synchronously submit only admission and disconnect handling to the coordinator. Painting stays on its own queue. The same instrumented sandboxed service then passed 100 consecutive admission scenarios with ThreadSanitizer configured to halt on errors. The protocol and desktop clients passed separate ThreadSanitizer runs. Mac `leaks` reported zero leaked bytes across five test host runs.
- Thirteen full Mac suites recorded **1,301 passed, 0 failed and 3 skipped**. All 187 renderer checks and thirteen installed consumer tests passed. Only `appkit_input` skipped while the Mac was locked. The two XPC suites were rerun after the synchronization change. The original process, child, CLI and painter passed three ASan/UBSan repeats.

### CSS matching work

The [renderer](../apps/renderer/paint.c) now limits selector matching and cascade work to 8,388,608 units per frame in the single-use child and the sandboxed service. The [accounting rules](architecture.md#renderer-process-boundary) cover selector groups, ancestors, term scans and declaration visits. The matcher polls for cancellation every 4,096 units. The public API and ordinary viewer retain their previous behavior.

The choice of workload came from the headless Release build. With 1,024 paragraphs, 32 rules each containing a single nonmatching class selector took 0.77–0.82 ms to load in three trials. Grouping 32 selectors per rule took 13.65–25.18 ms. At 2,048 paragraphs and 64 groups of 32, loading took 50.97–60.61 ms and layout took 1.34–1.44 ms. A rule count alone misses that cost.

- The [core tests](../tests/test_css_budget.c) measure work for individual documents and retry with the exact allowance, one unit less and zero. Failed replacements retain the previous text, selection, commands and memory usage. A failed media-query reflow leaves the original geometry in place. Both recover on the next successful operation.
- The [generated document](../tests/renderer_css_work.h) contains 2,048 paragraphs and 64 rules of 32 selectors each. Its 79,119 bytes fit the existing file and structural limits. The ordinary viewer's core loads and lays it out. It costs 12,607,488 units. The largest cost across 26 single-file examples and fixtures at widths of 320 and 800 was 4,614 units. The renderer allowance leaves room for that corpus while rejecting the larger workload. It does not cap parsing, layout or painting time.
- The [painter test](../tests/test_renderer_paint.c) checks that half of the repeated paragraphs fit in a single pass. A media query triggers a second pass which shares the same allowance and runs out. Both process transports reject the full page and subsequently render a valid one. The [window test](../tests/test_renderer_window_reload.c) retains the original page at offset 40 after rejection. On Cocoa and the dummy driver every displayed page pixel matched the scrolled reference. Retry displayed the replacement at offset zero.
- The [XPC test](../tests/test_renderer_xpc_admission.c) waits for an explicit acknowledgement that the worker reached a poll during CSS matching. It then disconnects that client and verifies that the queued page completes in the same service. This scenario ran in 100 consecutive admission cycles with the sandboxed service instrumented by ThreadSanitizer. The separately instrumented protocol client also passed. All eight desktop XPC tests passed three repeats.
- Both commands produced matching checksums for all 52 pre-change frames from the 26 files. In a separate seeded comparison, 4,096 combinations of selector lists, case, class whitespace and ID lengths around 64-byte boundaries matched the previous core byte for byte in both ordinary and budgeted rendering. The comparison included page height and all atlas pixels.
- Thirteen Mac configurations recorded **1,314 passed, 0 failed and 3 skipped**, including 187 renderer and thirteen installed consumer checks. Only `appkit_input` skipped while the Mac was locked. CSS, media reflow, the budget test, the painter, the process host, the child and CLI tests each passed three ASan/UBSan runs. Mac `leaks` reported zero leaked bytes for the budget, painter and admission clients.

### Paint work

The child and XPC service now [charge for visible painting and command traversal](architecture.md#renderer-process-boundary). In five Release child CLI trials at 1024×768, 512 overlapping full-size fills took a median 401 ms before the change. Moving them beyond the right edge reduced the median to 11 ms. Both files fit in 6 KiB. With the allowance, the visible case produced no output and took a median 74 ms to reject in the child and 83 ms over XPC. These are local observations, not time limits.

- Both transports painted 84 visible layers with every RGB byte checked and rejected 85. They also accepted 512 offscreen layers or 512 layers scrolled up by 704 pixels. Scrolling by only 512 pixels left enough visible to trigger rejection. A subsequent small page succeeded.
- [Painter accounting tests](../tests/test_paint_budget.c) cover the exact limit, one unit short, nested clips, cancellation before a fill, equal logical cost at 1× and 2×, and 8,192 traversal commands. The [renderer tests](../tests/test_renderer_paint.c) use a [2,048-layer page](../tests/renderer_paint_work.h) to check rejection, cancellation and all output pixels for smaller visible regions.
- The [XPC admission test](../tests/test_renderer_xpc_admission.c) pauses within painting, disconnects the client and checks the queued frame in the same service process. The XPC protocol and window reload tests passed 20 consecutive repeats each. [Window recovery](../tests/test_renderer_window_reload.c) retained the previous page and scroll on rejection. Retry showed the replacement. The child and XPC captures agreed byte for byte on each of Cocoa and the dummy driver. Seven leak checks reported zero leaked bytes.
- An initial Release run failed in `renderer_queue_file` without identifying the job. Delaying the host half-close by 30 ms in a temporary build reproduced an unexpected failure on job 1 with “Socket is not connected”. The [test child](../tests/renderer_fault.c) could reply and exit before request EOF. It now waits for EOF like the [real renderer](../apps/renderer/main.c). The delayed case and five stock Release repeats passed. The original failure is consistent with this race. Production transport and test timeouts are unchanged.
- Thirteen Mac configurations recorded **1,484 passed, 0 failed and 3 skipped**, including all 187 renderer and thirteen installed consumer tests. Only `appkit_input` skipped on the locked desktop. Thirty-three tests each passed three ASan/UBSan runs. All 70 stored frame checksums matched through both transports. Three report pages passed 6,253 layouts each in three builds.

### Request completion

One AppKit run of [reload stress](../tests/test_renderer_reload_stress.c) failed after 10.23 seconds without logging the result ID or status. Thirty isolated repeats and the full AppKit rerun passed. A temporary instrumented host reproduced a timeout once in 100 runs with four clients in parallel. The parent had already half-closed its socket and waited 9,998 ms for the reply header to a 1,048,448-byte request. In another 200 runs, a one-second diagnostic signal caught the child waiting for request EOF three times. All three replies arrived immediately after the signal.

The [child and test helper](../apps/renderer/request_end.h) now check for EOF using a nonblocking receive. When the socket would block, they wait for readiness and recheck at least every 100 ms while scheduled. Only an actual EOF succeeds. The parent deadline is unchanged. The temporary build passed 400 parallel stress runs with the same host instrumentation. [Protocol tests](../tests/check_renderer_child.py) delay the half-close beyond a recheck interval on a large request and verify rejection of a late trailing byte. The stress test now reports the job, status, elapsed wait and child totals on failure. After integration, four concurrent clients completed 100 stock runs and reaped all 2,100 children.

## Mac verification on December 23, 2026

At the 10 AM checkpoint, thirteen Mac configurations recorded **1,626 passed, 0 failed and 3 skipped**. This includes 189 renderer checks and thirteen installed consumer checks. Each AppKit configuration skipped only [foreground input](../tests/test_appkit_input.m) because its window could not gain focus while the session was locked. The remaining native checks passed.

The browser uses standalone SrvrUI `7ddcbd3`. The [first local page](../tests/fixtures/first-page.html) still opens, reflows and scrolls in a clean Debug build. Cocoa and SDL’s dummy driver agreed on the page height at 800px (421px) and 320px (443px). The 320 × 240 viewport reached the last line at offset 203. The [window test](../tests/test_window.c) compared every backing pixel with an offscreen replay at 1× and 2×. All 133 clean-build tests passed.

- **Rendering.** Both renderer transports reproduced 84 stored frame checksums and agreed with the SDL-free child on seven ferry views. The new [repeatable comparison](../tests/check_renderer_parity.py) checks 20 views of nine pages, including widths 440 and 441 at the ferry breakpoint. A one-pixel change and a truncated PPM both produced the expected diagnostics. A fresh build of only the documented [XPC bundle target](../README.md#try-the-macos-xpc-renderer) passed all five XPC checks.
- **Repeated rendering.** The comparison passed three repeats in both XPC configurations. A further desktop run repeated the comparison, XPC window reload and child reload stress 30 times each. All 600 frame pairs matched, each window reloaded and each stress run reaped every child it started.
- **Embedding.** The [relocation test](../tests/check_install.cmake) now compares the guide and both license notices to their source bytes. It also passed with custom install paths containing spaces. The [C++17 client](../tests/package/smoke.cpp) checked decoded text, accessibility and the hit boundaries of a right-aligned link in core, SrvrUI and Core Text modes. All three clients ran from the relocated Release package without SDL and reported zero leaked bytes.
- **Mac paths.** Both installed applications built from a relocated `Musée 東京/lecteur local` prefix. The offscreen example wrote both views to one image. In the Cocoa sample, keyboard activation and a click on the wrapped link each reached offset 690 and returned to the top. Renaming the timetable to `Traversée 南.html` preserved all five viewer captures and the 440px child and XPC frames.
- **Additional checks.** Each of 48 selected tests passed three ASan/UBSan runs. Sixteen atlas Release test programs reported zero leaked bytes. The Release and sanitizer builds of the standalone interpreter each passed all nine tests. These runs and the clean build are separate from the configuration totals.

### Foreground Mac input

All 16 [AppKit checks](../README.md#try-the-mac-accessibility-bridge) ran in a foreground session across Debug, atlas Release and ASan/UBSan. The three previously skipped checks passed. The extended [input test](../tests/test_appkit_input.m) then passed three consecutive runs in each configuration. It delivers Escape through AppKit during simulated SDL composition and checks that focus and the committed text survive. On [Tag a sighting](../examples/tag.html), typing `ow` and pressing Return exposes the length error as static text. Adding `l` clears that error. Return exposes the 14-byte offline preview for `tag=owl&place=`.

A later integrated ASan/UBSan run failed the static-text assertion for the validation notice in `appkit_input` at line 105. The cause remains unknown. VoiceOver speech and composition with a physical input method are deferred while rendering compatibility takes priority.

### Initial rendering compatibility verification

Before the parallel work, the full Debug, ASan/UBSan, atlas Release, core, XPC and desktop XPC suites passed 745 checks across six configurations. The [relative padding and color](#relative-lengths-and-background-colors) work then received two additional regression cases. One compares the painted result against explicit margins. The other checks which side of the first red-channel rounding threshold `0.1960784%` and `0.1960785%` fall on. The color parser now retains fourteen decimal places. All 64 selected checks across those configurations passed on the final code.

- A fresh Git export of `ddf6060` built against the standalone toolkit and passed all 134 Debug tests. Its [offline runner](../tests/test_wpt_baseline.c) matched all 17 supported references exactly and skipped one XHTML reference.
- The two scripted examples produced 17 Cocoa captures identical to their earlier frames after replacing pixel sizes and hex colors in the timer with equivalent relative lengths and RGB syntax. A local check of the child renderer verified all 4,096 three-digit hex colors across 65,536 pixels.
- Twenty-five selected ASan/UBSan tests passed three consecutive runs. Eight atlas Release test executables reported zero leaked bytes. These six configurations exclude the optional AppKit adapter.

### Parallel compatibility verification

A clean Git export of `32baa12` passed all 135 Debug tests against standalone SrvrUI. The working tree also passed all 135 Debug and 135 ASan/UBSan checks after the DOM changes, with 56 targeted checks across atlas Release, core and desktop XPC. The atlas Release executables for HTML, CSS, alpha paint, unary expressions and DOM mutation reported zero leaked bytes.

The [joint regression](../tests/test_script_paint.c) starts with a hidden `div`. A script increments a numeric object property, sets the text to “Count 3” and changes the class. After the host publishes the batch, the author display rule reveals the text over a translucent red background. The complete frame must match a separately parsed opaque reference. The first run identified the paragraph-only restriction in the DOM binding. The [mutation tests](../tests/test_script_mutation.c) now exercise block and inline updates, clear and refill, rejection of nested or cached control content, and rollback when a batch attempts a second target.

The first parallel pass of the [pinned comparison](#pinned-reftest-baseline) matched 25 references pixel for pixel. The single XHTML reference remains skipped until the parser can preserve XML and CDATA. A separate child-renderer sweep checked every alpha byte over four source and backdrop pairs, with 8,192 RGB pixel comparisons.

The [observing loop](../examples/observations-loop.js) still scores 8 using `hour++` and `score += 2`. Both standalone builds passed all nine tests. Release and ASan/UBSan each matched Node on 618 fixed cases and 3,000 generated programs. A separate local comparison checked 960 combinations of initial values, binding and member targets, returned and stored values and receiver call counts. All matched Node.

The additional update cases use the [local unit tests](../tests/test_script_unary.c) and [Node comparison](../tests/compare_script.mjs). The pinned Test262 update directories contained no suitable unchanged cases for this adapter. For example, common positive cases use `var`, which the interpreter does not implement.

### Border, textarea and loop verification

Debug, ASan/UBSan, atlas Release, core and desktop XPC passed 651 checks across five Mac configurations. A fresh Git export of `d6ed123` passed all 136 Debug tests. The offline runner matched 27 WPT references exactly, including both `currentColor` cases. The XHTML reference remains skipped.

- A separate renderer sweep checked all 256 border alpha values against calculated colors in border-box and content-box modes. All 4,096 corner and edge pixels and 1,024 fill and backdrop pixels matched. Six atlas Release executables reported zero leaked bytes.
- Three textarea pages matched escaped, preformatted text references byte for byte. The cases covered CRLF, numeric references and embedded markup. The test uses the complete preformatted text run because its spaces are preserved.
- Release and ASan/UBSan each passed nine standalone interpreter tests and matched Node on 641 fixed cases. Release also matched 3,000 seeded programs and a separate local matrix of 300 classic loop programs. The [joint paint test](../tests/test_script_paint.c) runs a loop with `continue` and changes a class and text. It compares the frame before and after publication with independently parsed references using explicit colors.

### Structural selector and wrapping verification

Debug, ASan/UBSan, atlas Release, core and desktop XPC passed 656 checks across five Mac configurations. A fresh Git export of `53e67f3` passed 137 Debug tests. Seven atlas Release executables reported zero leaked bytes. The [offline runner](#pinned-reftest-baseline) matched 28 references exactly, including the root selector test. The XHTML pair remains skipped.

- The [joint paint test](../tests/test_script_paint.c) clears a paragraph with `&&=` and restores it with `||=`. Its background depends on `:nth-child(2):only-of-type:empty` after a hidden sibling. Each frame matches a separate page with explicit colors, including a repeated call that skips the assignment.
- A local matrix matched 672 computed colors against an independent sibling walk for four positional selectors and 12 formulas. Another 34 frame comparisons covered breaks beside spaces and newlines, link selection and widths around the wrap threshold. Horizontal marker positions can precede pending collapsed space at a `wbr`. Fragment navigation currently uses only the vertical position.
- Release and ASan/UBSan each passed nine standalone interpreter tests and matched Node on 695 fixed programs. Release matched 3,000 generated programs. Another local comparison matched 324 combinations of logical assignments, values, targets and loop control within the supported subset. Nested function declarations remain unsupported.

### Whitespace and loop verification

Debug and ASan/UBSan each passed 138 tests. Atlas Release passed 135. Five Debug leak checks reported zero leaked bytes. The offline WPT subset matched 29 references with one XHTML skip.

- The [pinned wrapping test](../third_party/wpt/css/css-text/white-space/white-space-wrap-after-nowrap-001.html) initially differed by 1,688 pixels. One row lost the wrap opportunity when two spaces collapsed across a `nowrap` and a normal span. All eight rows now match the [reference](../third_party/wpt/css/css-text/white-space/reference/white-space-wrap-after-nowrap-001-ref.html) exactly. The local runner also checks the reference geometry and ink on both lines in every row. The separate upstream `white-space-nowrap-011` pair matched locally but remains outside the baseline because both pages clip overflow and the renderer lacks the requested monospace font.
- A separate [layout regression](../tests/test_layout.c) caught a checkbox drawn at x=30 outside a 25px column. Its adjacent space belonged to a nonwrapping span, but the parent still permitted a break at the checkbox. The control now starts the next line at x=0. Tests cover the reverse boundary and an image inside a nonwrapping parent.
- A local sweep matched 3,240 rendered frames, heights and selected text layouts for `pre-line` and `nowrap` across 27 widths, three zoom levels, two selection states and ten space and newline patterns. The [joint script and paint check](../tests/test_script_paint.c) runs a do-while loop with `continue`, writes a string with newlines, then changes only the class. The DOM string stays intact while selectable text and pixels change to match explicit breaks.
- Release and ASan/UBSan passed nine standalone interpreter tests each and matched Node on 715 fixed cases. Release matched 3,000 generated programs. A separate local comparison matched 182 loop cases with nested scopes, catches, early exits and condition calls.

### Decoration and exponentiation verification

Debug, ASan/UBSan, atlas Release, core and desktop XPC passed 666 checks across five Mac configurations. A clean Git export of `5002cd1` passed all 139 Debug tests. Five atlas Release executables reported zero leaked bytes. The [offline runner](#pinned-reftest-baseline) matched 33 references exactly, including four decoration pairs. One XHTML pair remains skipped.

- The [line test](../third_party/wpt/css/css-text-decor/text-decoration-line.html) includes declarations below the original 600px canvas. The taller canvas now covers all 880px. The reference must contain twelve long strokes so silently dropping the properties cannot pass. The eight new HTML files retain their upstream bytes, including final blank lines in the shorthand pair.
- A local sweep matched 400 frames comparing HTML defaults with CSS on wrapped text. It covered two widths, two zoom levels, scrolling, selection, linked text, focus and both display scales. A separate 49-case matrix checked shorthand ordering, invalid groups and color resets. The [script paint test](../tests/test_script_paint.c) publishes a computed total of 512 and changes an underline to a green strike. It checks both frames against independently parsed HTML defaults.
- Release and ASan/UBSan each passed nine interpreter tests and matched Node on 837 fixed cases. Release matched 3,000 generated programs. A separate 370-case matrix covered exponent chains, update expressions, unary syntax and fractional powers. Platform math library rounding can still differ for other inputs.

### Paragraph alignment

- The [HTML reader](../src/html/html.c) handles [presentation hints](https://html.spec.whatwg.org/multipage/rendering.html) for left, center and right alignment on paragraphs, headings and divisions. Divisions also accept `middle`. The `center` element centers text in a block. Author styles can override these hints. Legacy alignment of descendant boxes remains open.
- [First-line indentation](https://www.w3.org/TR/css-text-3/#text-indent-property) supports signed absolute lengths, whole percentages, unitless zero, `em` and `rem`. The [layout checks](../tests/test_text_align.c) cover wrapping, leading breaks, nested blocks, zoom and negative overhang at clipping boundaries. The [pixel checks](../tests/test_align_paint.c) compare links and selection with explicit margins at 1× and 2×.
- [Last-line alignment](https://www.w3.org/TR/css-text-3/#text-align-last-property) applies before forced breaks and at the end of a block. It accepts `auto`, `left`, `center`, `right`, `start` and `end`. The [CSS Text shorthand](https://www.w3.org/TR/css-text-3/#text-align-property) resets last-line alignment to `auto` for ordinary alignment values. This remains a left-to-right subset. Justification, `hanging`, `each-line` and general visible overflow are open.
- The [pinned comparison](#pinned-reftest-baseline) matched every pixel. In a temporary copy, changing the test to left alignment produced 812 differing pixels. Both upstream files retain their original blank line at EOF to preserve the pinned Git blob IDs.

### Bitwise operators

The [interpreter](../src/script/primitive.c) implements [Number bitwise operations](https://tc39.es/ecma262/multipage/ecmascript-data-types-and-values.html#sec-numeric-types-number-bitwiseNOT) and all six binary compound assignments on names and dot properties. [Tests](../tests/test_script.c) cover sign extension, unsigned results, masked shift counts, precedence, primitive coercion and single evaluation of a receiver. BigInt and object-to-primitive conversion remain unsupported. A [scripted paint check](../tests/test_script_paint.c) shifts a mask, tests a flag and changes text and class together. After publication the indented result matches a static page with an explicit margin.

### Paragraph and bitwise verification

Debug, ASan/UBSan, atlas Release, core and desktop XPC passed 666 checks across five Mac configurations. Seven atlas Release executables reported zero leaked bytes. A regression caught inherited last-line alignment overriding a child’s HTML alignment hint. Resetting last-line alignment at the hint before applying author styles restored the expected pixels.

- A local sweep compared 1,125 paragraph layouts with equivalent explicit margins at 25 widths, five signed percentages and all nine combinations of left, center and right alignment for ordinary and final lines. All 2,250 canvases matched across 1× and 2× with selection and scrolling on the second pass. A separate fixed-metric sweep covered 54 layouts and 308 link hits at two zoom levels.
- Release and ASan/UBSan each passed nine standalone interpreter tests and matched [Node](../tests/compare_script.mjs) on 1,543 fixed inputs. Release also matched 3,000 generated programs and a local set of 1,152 operator precedence, chained assignment and receiver evaluation cases. Sampled [Test262 shift cases](https://github.com/tc39/test262/blob/3bdf15a6e251c469fea90cc613486b84272785a7/test/language/expressions/left-shift/S11.7.1_A2.1_T3.js) require unsupported `instanceof` and `new` syntax. That bitwise check used the existing Test262 selection.

### Horizontal content distribution

The [CSS alignment](https://www.w3.org/TR/css-align-3/#propdef-justify-content) subset supports start, end, center, space-between, space-around and space-evenly in left-to-right [flex rows](#flex-rows) and [grid columns](#grid-layout). Left and right follow physical start and end in this writing direction. Flex-start and flex-end follow the [flex direction](#flex-flow-and-content-alignment). Normal and stretch pack flex items at flex-start. A single subject centers for around and evenly, and starts for between. Flex items can overflow at either edge under positional alignment. Distributed spacing uses the line origin when space runs out. Flex [auto margins](#item-alignment) consume positive free space before distribution. Safe and unsafe modifiers remain open.

[Layout tests](../tests/test_flex.c) cover hidden items, zoom, growth and single-item rounding. [Grid tests](../tests/test_grid.c) include fixed and fractional tracks. [Pixel and link checks](../tests/test_flex_paint.c) cover 24 combinations of layout, alignment and display scale. The [script paint check](../tests/test_script_paint.c) uses prefixed integers and a mask to change an item’s width and text. The middle item moves from 70px to 80px on publication.

### Linear gradients

- [CSS Images](https://www.w3.org/TR/css-images-3/#linear-gradients) supplies the stop ordering and interpolation rules. `background-image` and the single-image `background` shorthand support `linear-gradient` and [`repeating-linear-gradient`](https://www.w3.org/TR/css-images-3/#repeating-gradients) in four cardinal directions, four corner directions and numeric angles, with bottom as the default. The [direction tests](../tests/test_gradient_direction.c) compare keywords and angles in degrees, gradians, turns and radians at both densities. Numeric angles resolve to hundredths of a degree. A corner keyword adapts to the aspect ratio of the padding box. Reversed sampling preserves positioned stops and repeating bands. A single layer accepts a color and a gradient in either order. A color alone in the shorthand clears the image. A color longhand preserves it.
- The parser accepts two to twelve solid or translucent stops within 2,047 bytes. Positions can be omitted or specified as signed absolute lengths up to 32,767px, percentages up to ±1,000% with two decimal places, or bounded calculations. A [two-position stop](https://drafts.csswg.org/css-images-4/#color-stop-syntax) counts twice. Equal positions produce a hard edge. The [pixel tests](../tests/test_background_clip.c) check the padding-box origin, all three clips, scrolling, fractional zoom and both densities. [Canvas tests](../tests/test_alpha_paint.c) cover decreasing positions, repetition, root and body propagation, and a translucent overlay.
- Exponent angles, multiple layers, color hints and explicit interpolation spaces remain open. Canvas gradients use viewport dimensions and inline backgrounds use fragment dimensions.

The [radial gradient tests](../tests/test_radial_gradient.c) cover circles and ellipses, off-center origins, explicit radii, all four [extent keywords](https://www.w3.org/TR/css-images-3/#radial-gradients), repetition, transparent stops and clipped repaints. Eight hard-edge comparisons against Chrome at two densities went from 102,400 differing pixels to zero. Mixed length-percentage calculations for radii remain open. The center shares its position parser with [replaced content](../tests/test_object_position_calc.c), including supported mixed calculations.

The [background tile tests](../tests/test_background_tile.c) resolve [size and position](https://www.w3.org/TR/css-backgrounds-3/#background-size) against the full positioning area. A zero dimension exposes the underlying color. Percentage offsets use the space left after sizing. A single gradient layer accepts longhands or the [background shorthand](https://www.w3.org/TR/css-backgrounds-3/#background), including variable substitution. The first box keyword sets the origin and the second clips the paint. A lone box keyword sets both. A slash following the position introduces the tile size. The shorthand resets omitted components. Tile sizes round to whole layout pixels. The pinned two-ellipse comparison went from 92,300 differing pixels to zero across both densities. Shifting the right reference ellipse left by 1px in a temporary copy produced 160 differences at 1× and 640 at 2×. Packing node flags kept the Mac node at 840 bytes with the 556-byte style.

[Repetition tests](../tests/test_background_repeat.c) cover independent axes, single tiles and [spaced tiles](https://www.w3.org/TR/css-backgrounds-3/#background-repeat). A single spaced tile uses the specified position. The `round` mode fits a positive whole number of tiles along each selected axis and keeps the resulting period and position fractional. The tests sample 19px gradients inside a 38px area at 25%, 50% and 75% offsets, including split paint clips. Offsets use the requested size before fitting, as in Chrome. A comparison of round patterns dropped from 43,808 differing pixels to 2,176 out of 102,400. Filtering at fractional boundaries still differs. The gradient leaves the color beneath it visible in gaps. A comparison of eight tile patterns in Chrome at two densities went from 74,000 differing pixels to zero out of 102,400. Narrowing the common background sizing reference from 200px to 198px produced 4,000 differences per pair across both densities.

Three additional comparisons against Chrome used eight tile patterns apiece at two densities, 102,400 pixels per comparison. The shorthand cases went from 70,480 mismatches to zero. Three-component [background positions](https://www.w3.org/TR/css-backgrounds-3/#background-position) went from 14,560 to zero. Separating the positioning area from the clipping area reduced 4,201 differences to 46, all on hard edges at 1×. Canvas propagation still uses the viewport as its sizing area. Multiple layers and fixed attachment remain open.

[Transition hints](https://www.w3.org/TR/css-images-3/#coloring-gradient-line) share the twelve-entry limit with color stops. Linear, radial and angular ramps place the halfway color at the hint using the CSS power curve. The [tests](../tests/test_conic_gradient.c) check a square-root ramp sample by sample, including its two-thirds mean when a repeat is narrower than one pixel. The angular calculation pair fell from 50,000 differences to zero. Changing only the first hint to half a turn produced 49,932 differences in a temporary copy. In eight Chrome controls, mismatches fell from 102,400 pixels to 51,779. Both endpoint hints matched exactly. Smooth ramps still differed by up to 24 channel levels.

[Conic gradients](https://www.w3.org/TR/css-images-4/#conic-gradients) measure clockwise from the upward ray and accept a starting angle and a center. The [sampler tests](../tests/test_conic_gradient.c) cover shifted, repeated and clipped tiles, transparency and invalid declarations. Stop positions retain signed thousandths of a degree until sampling. The engine compares percentages and angles against a full turn in bounded sums, differences, minima, maxima and clamps. A one-degree change in the calculated stop affected 106 pixels in the comparison-function pair across both densities. Changing the starting angle by one degree in a temporary copy of the positive angle test produced 340 differing pixels at 1× and 1,368 at 2×. Across eight Chrome cases, the difference fell from 101,200 to 5,475 pixels out of 102,400. All remaining channel differences were at most one level and arose in a smooth out-of-range ramp.

The [non-square WPT pair](../third_party/wpt/css/css-images/linear-gradient-non-square.html) checks four corner directions against numeric angles. Its former empty output failed the nonblank guard. It now matches at both densities. Shifting a reference angle by one degree in a temporary copy produced 210 mismatches at 1× and 842 at 2×. A Chrome comparison went from 102,400 mismatched pixels to 325. Every remaining difference lay on a numeric gradient’s exact halfway line. All four keyword cases matched.

[Translucent stops](../tests/test_gradient_direction.c) blend against the background color and the existing surface. Across eight Chrome comparisons, differences fell from 89,560 pixels to 21,360 of 102,400. Each remaining channel difference was at most one level. The tests include a fade across a two-color backdrop and repeating bands over a translucent background.

### Prefixed integer literals

The [lexer](../src/script/lexer.c) recognizes [hexadecimal, octal and binary integers](https://tc39.es/ecma262/multipage/ecmascript-language-lexical-grammar.html#sec-literals-numeric-literals) with either prefix case. It rejects missing digits, wrong-base digits, misplaced separators, BigInt suffixes and source values above 2⁵³ − 1. Existing string conversions retain their separate rounding and sign rules. The preliminary sizing pass now propagates cancellation and document retirement encountered within a token. [Unit tests](../tests/test_script.c) check cancellation during a long run of zeros.

The [pinned Test262 selection](../third_party/test262/test/language/literals/numeric) adds six unchanged [parse negatives from revision 3bdf15a](https://github.com/tc39/test262/tree/3bdf15a6e251c469fea90cc613486b84272785a7/test/language/literals/numeric). The [local check](../tests/check_script_radix.cmake) verifies each hash, metadata and exact byte offset of the syntax error. A temporary valid replacement for each malformed token reached the runtime guard instead. The local selection now covers 21 upstream inputs and still lacks the complete Test262 harness and execution modes.

### Distribution and gradient verification

- Debug, ASan/UBSan, atlas Release, core and desktop XPC passed 666 checks plus the new literal fixture check in each configuration. A clean Git export of `fd89ba2` passed all 140 Debug tests. Nine atlas Release executables reported zero leaked bytes.
- The [offline baseline](#pinned-reftest-baseline) gained nine exact pixel matches. In temporary copies, changing the seven alignment values and replacing the two gradient images with solid red made all nine fail. Differences ranged from 2,500 to 120,000 pixels per page.
- Release and ASan/UBSan passed ten standalone interpreter checks each and matched Node on 1,576 fixed inputs. Release also matched 3,000 generated programs.

### Item alignment

- [CSS Box Alignment](https://www.w3.org/TR/css-align-3/#place-items-property) gives the container defaults and each child its own override. The [cascade](../tests/test_css.c) expands `place-items` and `place-self` into independently ranked align and justify longhands. A single value sets both axes. The subset includes start, end, center, stretch, normal (treated as stretch), flex and self start/end aliases, left/right for justify and auto for the self properties.
- [Flex rows](../tests/test_flex.c) resolve flexible lengths, then share remaining width between [auto margins](https://www.w3.org/TR/css-flexbox-1/#auto-margins) before applying `justify-content`. Vertical auto margins take precedence over item alignment in flex and grid. Center and end move the entire item including descendants and clips. [Paint tests](../tests/test_flex_paint.c) check the resulting frame.
- [Grid items](https://www.w3.org/TR/css-grid-1/#grid-align) can align on both axes. [Geometry checks](../tests/test_grid.c) cover explicit and percentage sizes, padding, margins and auto widths. For non-stretched auto widths, empty boxes and single plain ASCII text nodes use intrinsic widths. More complex content retains available-width sizing. Baselines, legacy justification, overflow modifiers and general intrinsic sizing remain open.
- Signed `em` and `rem` insets resolve after the font cascade. The 16 new [pinned comparisons](#pinned-reftest-baseline) all match their reference pixels. Changing only the alignment declarations in temporary test copies made every new pair fail, with 4,313 to 30,000 different pixels per pair.

### Numeric separators

The [lexer](../src/script/lexer.c) accepts a single underscore between digits in supported decimal, binary, octal and hexadecimal integer literals. It keeps the existing exact integer limit, decimal leading-zero rule and string conversion behavior. The [fixture check](../tests/check_script_radix.cmake) adds six unchanged [Test262 parse negatives](../third_party/test262/test/language/literals/numeric/numeric-separators). Replacing each malformed literal with `1_0;` in a temporary copy reached the runtime guard. The [scripted paint test](../tests/test_script_paint.c) uses separated integers to update text and change a flex item's alignment in one published frame.

### Item alignment and separator verification

On macOS, Debug (140), ASan/UBSan (140), atlas Release (137), core (105) and desktop XPC (149) passed all 671 checks across those configurations. A clean Git export of `c591ee2` passed all 140 Debug checks. Seven atlas Release executables reported zero leaked bytes. All 29 WPT and six Test262 files used in the new comparisons matched the pinned Git blobs, including the shared flex reference.

Standalone Release and ASan/UBSan passed ten checks apiece and matched Node on 1,608 fixed cases. Release matched a further 3,000 generated programs.

### Flex flow and content alignment

The [flex-flow shorthand](https://www.w3.org/TR/css-flexbox-1/#flex-flow-property) combines `row`, `row-reverse`, [`column` or `column-reverse`](#flex-columns) with `nowrap`, `wrap` or `wrap-reverse` in either order. Omitted components reset to their defaults. [CSS tests](../tests/test_css.c) distinguish logical start and end from flex-relative alignment and check longhand precedence, invalid combinations and inheritance.

- [Flex layout](../src/layout/layout.c) groups items by outer base width and column gaps before resolving flexible lengths and auto margins independently on each line. An oversized first item gets its own line. A wrapped container with just one line still honors `align-content`. A nowrap line uses the container’s cross size.
- [Content alignment](https://www.w3.org/TR/css-align-3/#distribution-values) includes start, end, flex-start, flex-end, center, stretch, space-between, space-around and space-evenly. The `place-content` shorthand sets both axes. Grid stretch divides positive spare height between implicit auto rows. Fixed tracks retain their sizes. [Nested grid tests](../tests/test_grid.c) check a fixed track supplying the height to a reversed flex group and a centered child grid across a width change.
- Reversal changes visual positions while selection and keyboard navigation retain document order. [Geometry tests](../tests/test_flex.c) cover overflow, hidden items, growth and margins. [Paint tests](../tests/test_flex_paint.c) check every pixel and link hit against independent rectangles under both directions, both wrap orders, two zoom settings and two display densities.
- [Repeating gradients](#linear-gradients) repeat from the first through the last resolved stop. The [painter tests](../tests/test_alpha_paint.c) check scroll, a shifted origin, hard edges and averaging over zero-length and subpixel periods. Before repetition support the new space-between test differed by 11,100 pixels.
- This subset uses horizontal left-to-right writing. Baseline alignment and general intrinsic sizing remain open. A fixed grid row can supply a nested layout’s height before child layout. Stretching an already measured auto-height item adjusts its painted box and clip without a second layout of its descendants.

### Comma expressions and declaration lists

The [compiler](../src/script/compiler.c) evaluates [comma expressions](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-comma-operator) left to right and discards intermediate results. A parenthesized sequence yields a value, so `(0, obj.x)++` is invalid and `(0, obj).x++` can update a property. Commas between arguments, object entries and [lexical bindings](https://tc39.es/ecma262/multipage/ecmascript-language-statements-and-declarations.html#sec-let-and-const-declarations) still separate entries.

- A `let` or `const` statement can declare several names. Initializers can use earlier bindings while later bindings remain uninitialized. [Interpreter tests](../tests/test_script.c) check duplicates, missing initializers, nested scopes, temporal dead zones and binding limits. Destructuring remains outside the subset.
- A [scripted frame comparison](../tests/test_script_paint.c) stages text and width-class writes to one item in a reversed flex row. The old frame remains visible before publication. After publication the next item wraps and the new pixels match an absolutely positioned reference.

### Flex flow and expression verification

- The [pinned baseline](#pinned-reftest-baseline) added 15 exact comparisons. Changing only the alignment values in temporary copies failed all 15 at each density. All 25 files for the new pairs matched upstream Git blobs. At 2×, a uniform reference is valid only when the test expects that exact solid color over the full viewport, as in the `:root` comparison.
- All 671 macOS checks passed across Debug, ASan/UBSan, atlas Release, core and desktop XPC. After extending the reftest runner to both densities, the affected check passed again in all four builds with painting enabled. Eight atlas Release executables reported zero leaked bytes.
- Standalone Release and ASan/UBSan each passed ten checks and matched Node on 1,646 fixed cases. Release also matched 3,000 generated programs.

### Flex columns

The [column and column-reverse directions](https://www.w3.org/TR/css-flexbox-1/#flex-direction-property) use height as the main size in horizontal writing. [Layout](../src/layout/layout.c) measures each block, including vertical margins and edges, before assigning it to a column. Wrapping can use a fixed height, a height supplied by a grid track or a maximum height. Row gaps separate items and column gaps separate lines. Flexible lengths and main-axis auto margins resolve separately within each line.

- [Column tests](../tests/test_flex.c) cover natural heights, reversed overflow, fixed and auto bases, alignment, source-order selection, auto margins, zoom and hit testing. The [pixel checks](../tests/test_flex_paint.c) compare scrolled frames and link hits at two zoom levels and both densities.
- [Seven geometry fixtures](../tests/test_wpt_flex_geometry.c) supplement the pixel baseline. [Column reverse gap](../third_party/wpt/css/css-flexbox/column-reverse-gap.html) checks a 40px height and three offsets at 100% and 200%. The [fixed-height](../third_party/wpt/css/css-flexbox/align-content-vert-001a.html), [maximum-height](../third_party/wpt/css/css-flexbox/align-content-vert-001b.html) and [reverse-wrap](../third_party/wpt/css/css-flexbox/align-content-vert-002.html) cases and their [horizontal counterparts](../third_party/wpt/css/css-flexbox/align-content-horiz-001a.html) check 432 annotated elements at 100%. The adapter compares widths, heights and coordinates with all 1,728 upstream values, adding the fixtures’ 8px body margin to the engine’s zero-origin coordinates. It reads the metadata directly and does not execute the upstream script harness.
- The [automatic width calculation](../src/layout/layout.c) handles simple blocks, fixed-width floats, plain text and empty items. Complex intrinsic sizes and a second layout of nested contents after a column item changes height remain open.

### Computed property access

[Bracket access](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-property-accessors) supports reads, plain and compound assignments, short-circuit assignments and prefix and postfix updates on ordinary objects. The [interpreter tests](../tests/test_script.c) check evaluation order, dot and bracket access to the same field, UTF-16 names, embedded NULs, collection under memory pressure and later evaluations in the same realm. A comma in the key expression consumes no additional lexical binding.

- [DOM tests](../tests/test_script_dom.c) verify that bracket access to a host object returns a type error and leaves the document intact. The [scripted paint test](../tests/test_script_paint.c) uses a computed field on a plain object to choose a class. Publishing the class and text together moves the next column item from 25px to 40px. Both frames match absolute-position references.
- Strings and supported primitive conversions can supply keys. Object conversion, `__proto__` and bracket access on primitive receivers remain unsupported.

### Column and computed property verification

- All six new WPT files matched the pinned Git blobs. Changing the grid’s vertical distribution in a temporary copy produced 2,500 differing pixels at 1× and 10,000 at 2×. Changing column direction or container width in copies of the four geometry fixtures caused 156 mismatches.
- All 676 macOS checks passed across Debug (141), ASan/UBSan (141), atlas Release (138), core (106) and desktop XPC (150). Nine Debug executables reported zero leaked bytes. Standalone Release and ASan/UBSan each passed ten interpreter checks and matched Node on 1,671 fixed programs. Release matched a further 3,000 generated programs.

### Floats and clearance

The [float rules](https://www.w3.org/TR/CSS22/visuren.html#floats) let text use the space beside a left or right float. A float that cannot fit moves down to the next available margin edge. The [layout checks](../tests/test_float.c) cover wrapping, clearance, nested blocks, clipped containers, zero-height boxes and the difference between a float and a flex item. The [paint checks](../tests/test_float_paint.c) compare each visible pixel and link target after scrolling at two zoom levels and both densities.

- The [cascade](../src/css/css.c) accepts `float` and `clear` with `none`, `left`, `right`, `inline-start` or `inline-end`. Only `clear` also accepts `both`. Logical sides assume horizontal left-to-right text. Absolutely positioned boxes ignore floats. A [flow root](https://www.w3.org/TR/CSS22/visudet.html#root-height) includes descendant floats in its automatic height.
- This subset handles simple automatic widths. General shrink-to-fit sizing, floating form controls, full paint ordering and splitting arbitrary inline content around floats remain open. Line exclusions use the top of the line.
- A regression check caught a preceding line moving with a wide, relatively positioned float. Layout now finishes the float’s translation before emitting the pending line.
- The [combined script and paint test](../tests/test_script_paint.c) increments a computed field, then uses compound assignment to update it again. Text and class changes move a float from left to right after publication. The staged and published frames match independent absolute-position references.

### Float and computed update verification

- All 686 macOS checks passed across Debug (143), ASan/UBSan (143), atlas Release (140), viewer-disabled Release (108) and desktop XPC (152).
- All 40 added WPT files matched the pinned Git blobs. Switching the float side or disabling float placement or flex wrapping in temporary test copies changed all 19 new pairs at both densities. Removing floats from the three horizontal geometry fixtures caused 213 mismatches.
- A separate scanline model checked 8,000 placements across 250 generated pages in Debug and under ASan/UBSan. It scanned all preceding rectangles at each candidate height to check both sides, positive margins and clearance. All coordinates agreed. Ten Debug executables reported zero leaked bytes.
- Standalone Release and ASan/UBSan each passed ten interpreter checks and matched Node on 1,748 fixed programs. Release also matched 3,000 generated programs.

### Minimum sizes and fit-content

The [minimum size properties](https://www.w3.org/TR/css-sizing-3/#min-size-properties) now constrain block boxes and decoded images. A conflicting minimum wins over a maximum. In border-box sizing, padding and borders count toward the limit. Widths can use percentages of the containing block and character widths. [Inherited character widths](../tests/test_ch_width.c) retain the original font size through zoom. Text inputs honor minimum widths. Automatic intrinsic minimums and general intrinsic layout remain open.

- [Flex sizing](https://www.w3.org/TR/css-flexbox-1/#resolve-flexible-lengths) counts minimums before wrapping. Items whose proportional share would be too small keep their minimum. The remaining items share the available space by weight. The [geometry tests](../tests/test_min_size.c) cover both axes, overflowing minimums, auto bases, unequal weights, float avoidance and alignment within a minimum-height flex or grid container. The [paint tests](../tests/test_min_size_paint.c) check pixels and link hits at two zoom levels and both densities.
- [Fit-content widths](https://www.w3.org/TR/css-sizing-3/#valdef-width-fit-content) measure plain ASCII text, simple block children and fixed-width floats. The same calculation applies to auto-width absolute boxes without two opposing horizontal insets. Mixed inline content, intrinsic sizing of complex nested layouts and the functional form of `fit-content()` remain unsupported.
- The [sizing adapter](../tests/test_wpt_sizing.c) uses three unchanged WPT files from the [existing pin](#pinned-reftest-baseline). The [precedence case](../third_party/wpt/css/css-sizing/min-width-max-width-precedence.html) requires a 260px absolute parent around a child with a 200px maximum and 260px minimum. The [percentage minimum](../third_party/wpt/css/css-sizing/percentage-min-width.html) resolves to 100px after the parent is sized. [Percentage padding](../third_party/wpt/css/css-sizing/fit-content-percentage-padding.html) adds 80px, 60px and 100px to two adjacent 50px floats. These are five static geometry checks. The adapter uses fresh copies for the resized containers and does not execute the WPT scripts. Mutating one declaration in a temporary copy of each fixture triggered all three regression checks.

### Object initializers

The [object initializer](https://tc39.es/ecma262/multipage/ecmascript-language-expressions.html#sec-object-initializer) accepts shorthand names and computed data properties in source order. A shorthand reads the current binding and a computed name converts its key before evaluating its value. The [interpreter checks](../tests/test_script.c) cover duplicate keys, uninitialized names, conversion failures, embedded NULs, UTF-16 and collection under memory pressure. [Scripted painting](../tests/test_script_paint.c) uses a shorthand value to stage a text and class update that increases minimum height and moves the next sibling.

Five [Test262 inputs](../third_party/test262/test/language/expressions/object) from [revision 3bdf15a](https://github.com/tc39/test262/tree/3bdf15a6e251c469fea90cc613486b84272785a7/test/language/expressions/object) check a missing shorthand binding and computed keys from identifiers, numbers, null and an assignment. The [local adapter](../tests/check_script_unary.cmake) checks file hashes and counts ten assertions. Its String helper covers the primitive inputs used here.

### Minimum size and initializer verification

- The full macOS matrix passed 701 checks across Debug (146), ASan/UBSan (146), atlas Release (143), viewer-disabled Release (111) and desktop XPC (155). After extending fit-content to grid and flex items, the percentage minimum fixture caught a regression in nested empty boxes. The correction restored the 100px parent and child. All 17 affected checks then passed in each build. Thirteen Debug executables reported zero leaked bytes.
- A separate iterative model froze items below their minimums and redistributed the remaining space until every item fit its constraint. In 2,000 generated row and column containers, all 13,880 positive item sizes and positions matched in Debug and under ASan/UBSan.
- All eight new upstream files matched the pinned Git blobs. Standalone Release and ASan/UBSan each passed ten interpreter checks and matched Node on 1,767 fixed programs. Release also matched 3,000 generated programs.

### Item order and painting

[CSS order](https://www.w3.org/TR/css-display-3/#order-property) sorts flex items and [auto-placed grid items](https://www.w3.org/TR/css-grid-1/#auto-placement-algo) by signed integer, lowest first. Items with equal values keep their source order. The layout uses that sequence before wrapping and reversing the axes. The [cascade](../tests/test_css.c) accepts signed 32-bit values and ignores integers outside that range. Plain text can supply a row item’s automatic basis when it is a single ASCII text node with ordinary whitespace.

- [Geometry tests](../tests/test_order.c) cover both flex directions, grid placement, nested ordering and a width query that reverses the order of two groups. Find skips clipped text and retains the selected occurrence across reflow. Keyboard focus and copied text stay in source order.
- [Paint tests](../tests/test_order_paint.c) check hit targets and pixels at both densities. Relatively positioned items can overlap siblings. An explicit numeric `z-index` creates a layer even on a static flex or grid item. Equal levels use the item sequence. Descendants of a positioned item with an automatic level share its enclosing stacking context. [Absolute children](#absolute-children-of-flex-and-grid-containers) participate in painting with an effective order of zero.
- [Two manual WPT pages](../tests/test_wpt_order.c) supplement the pixel baseline. [Negative order](../third_party/wpt/css/css-flexbox/order-001.htm) requires blue and orange 150px rectangles. [Lowest first](../third_party/wpt/css/css-flexbox/flexbox-order-from-lowest.html) requires three text items to occupy contiguous horizontal positions in the opposite order from their markup. The adapter checks the geometry specified by each page.
- A separate model counted the siblings preceding each item by priority and source position. Debug and ASan/UBSan matched 25,920 positions, text locations, focus transitions and link targets across 1,620 generated pages. These included duplicate priorities, both signed extremes, hidden children, four flex directions, both wrapping directions and auto-placed grids.

### Quoted and numeric object keys

[Object literals](#object-initializers) also accept quoted strings and supported nonnegative integer literals as data property names. Escapes decode to UTF-16. For example, `0x10` and `"16"` name the same field. Later definitions replace earlier ones. A quoted `__proto__` remains unsupported, including escaped spellings. [Interpreter tests](../tests/test_script.c) cover numeric separators, embedded NULs, surrogates and collection under memory pressure. The [combined paint test](../tests/test_script_paint.c) reads a quoted field and changes a class, moving a flex item from last to first only after publication.

### Item order and literal key verification

- The five macOS configurations passed 716 checks across Debug (149), ASan/UBSan (149), atlas Release (146), viewer-disabled Release (114) and desktop XPC (158). The first sanitizer run failed the [renderer child check](../tests/test_renderer.c) after an invalid spawn. The unchanged test passed three isolated repetitions and the complete sanitizer rerun. The cause remains undetermined.
- All ten added WPT files matched their pinned Git blobs. Mutating a declaration in temporary copies made all four new reftests fail at both densities and tripped both manual geometry checks.
- Standalone Release and ASan/UBSan each passed ten interpreter checks and matched Node on 1,781 fixed programs. Release also matched 3,000 generated programs. Thirteen Debug executables reported zero leaked bytes.

### Flexible lengths

The [flex shorthand](https://www.w3.org/TR/css-flexbox-1/#flex-property) sets three independent properties. [CSS tests](../tests/test_css.c) cover cascade order, importance, invalid declarations and inheritance. `flex-grow` and `flex-shrink` accept values from 0 through 32,767 in steps of 0.0001. `flex-basis` accepts auto, absolute lengths through 32,767px and percentages through 1,000% in steps of 0.01%. An omitted shorthand basis uses 0%. In a column without a definite height, a percentage resolves to content while an explicit 0px remains zero.

- [Layout](../src/layout/layout.c) uses sizes constrained by minimums and maximums to decide which items fit on a line. Each line then [distributes space](https://www.w3.org/TR/css-flexbox-1/#resolve-flexible-lengths) using the original bases. Growth uses the grow factor. Shrinkage uses the shrink factor multiplied by the inner basis. A gap, border or margin contributes to the occupied space without increasing that weight.
- [Geometry checks](../tests/test_flex_sizing.c) cover successive minimums, maximums, a minimum that exceeds a maximum, wrap, reversal, percentage bases and leftover space for auto margins. With 200px and 100px bases and a 100px maximum on the first item, a 180px line yields 100px and 80px. At 75px the same items shrink to 50px and 25px. [Paint checks](../tests/test_flex_sizing_paint.c) compare pixels and link targets in a scrolled, clipped viewport at two zoom settings and both display densities.
- The [automatic minimum](https://www.w3.org/TR/css-flexbox-1/#min-size-auto) uses the longest word of a simple ASCII text item in a row, or its full line for nowrap. Columns use measured content height. A declared main size can cap this minimum. Explicit zero minimums and hidden overflow allow further shrinking. Complex inline content, replaced items and full intrinsic sizing remain outside this subset.

The [WPT adapter](../tests/test_wpt_flex_sizing.c) checks six unmodified pages at 100% and 200% zoom. It checks [pixel](../third_party/wpt/css/css-flexbox/flex-basis-001.html), [zero](../third_party/wpt/css/css-flexbox/flex-basis-005.html) and [percentage](../third_party/wpt/css/css-flexbox/flex-basis-008.html) bases, [growth](../third_party/wpt/css/css-flexbox/flex-grow-002.html), [unequal shrink factors](../third_party/wpt/css/css-flexbox/flex-shrink-001.html) and [disabled shrinking](../third_party/wpt/css/css-flexbox/flex-shrink-005.html). These geometry checks of fills and clips complement the [pixel comparisons](#pinned-reftest-baseline) against a shared XHTML reference.

All six files matched their pinned Git blobs. Changing one declaration per page in temporary copies broke each geometry check. Twelve Debug executables reported zero leaked bytes.

An independent model repeatedly froze items that reached a size limit. It matched the layout results on 6,000 generated rows and columns in Debug and ASan/UBSan. Another 6,000 cases with larger factors and dimensions matched under ASan/UBSan. This comparison caught no further differences after correcting the calculation for bases above a maximum.

The five macOS configurations passed 731 checks across Debug (152), ASan/UBSan (152), atlas Release (149), viewer-disabled Release (117) and desktop XPC (161). The [geometry test](../tests/test_flex_sizing.c) passed again in each configuration after adding a case with 50 maximum shrink factors, 1,000% bases and 300% zoom. It checks cumulative rounding beyond a 64-bit intermediate product and recovery when a command limit interrupts reflow.

### Static XHTML input

Call [`sb_view_load_xhtml`](../include/srvr_browser/view.h) explicitly for the static UTF-8 subset. [The parser](../src/html/xhtml.c) requires a lowercase html root with the default [XHTML namespace](https://www.w3.org/TR/xml-names/). It handles an optional XML 1.0 declaration, comments, self-closing tags, numeric and predefined entity references and [CDATA](https://www.w3.org/TR/xml/#sec-cdata-sect). PUBLIC and SYSTEM identifiers are inert. No external DTD is fetched. The ordinary HTML loader, local site provider and viewer retain their HTML behavior.

- [Parser tests](../tests/test_xhtml.c) cover character decoding, line endings, duplicate attributes, mismatched tags, invalid input, node and depth limits and preservation of the previous document on failure. The subset excludes internal DTDs, custom entities, prefixed names, processing instructions, scripts, form controls and embedded media. It accepts up to 64 attributes per element and 128 levels of elements, subject to the view limits.
- The [installed C++ consumer](../tests/package/smoke.cpp) checks that CSS split within a property name across a CDATA boundary still sets a 23px height. In a separate sanitizer check all 139 truncated prefixes of an XHTML page left the previous commands, text and memory use unchanged. The complete page rendered its 24px block.

### Signed margins and overflow

[CSS margins](https://www.w3.org/TR/css-box-3/#margin-properties) accept signed absolute lengths and the existing em and rem units. Auto is distinct from −1px. [Layout tests](../tests/test_negative_margin.c) cover overlapping siblings, negative origins, auto widths, flex in both directions, grid and zoom. [Paint tests](../tests/test_negative_margin_paint.c) compare a negatively offset block with a positioned reference under a clipped ancestor and check overlapping links. ASan/UBSan matched 2,000 additional generated pages against signed coordinate and width calculations. [Parent and first-child tests](../tests/test_margin_collapse.c) cover the top edge of eligible in-flow blocks. Following [CSS 2.2 §8.3.1](https://www.w3.org/TR/CSS22/box.html#collapsing-margins), a chain contributes the largest positive margin plus the most negative one. For example, 10px, −6px and 20px contribute 14px. The same origin drives backgrounds, descendants, hit testing and the following block.

Top borders, nonzero top padding and independent formatting contexts separate these edges. [Overflow clipping](https://www.w3.org/TR/css-overflow-3/#overflow-properties) alone allows adjoining margins with `overflow:clip`. The [field test](../tests/test_field.c) distinguishes that case from a clipped flow root. The eight reduced fixtures improved from 8 to 16 exact frames out of 16 against Chrome 159 at two densities.

[Adjoining block siblings](../tests/test_sibling_margin.c) combine the largest positive and most negative margin in a group. A following block's eligible first-child chain participates in the same calculation. Whitespace, absolutely positioned children and simple empty blocks can leave the margins adjoining. When negative margins overlap, the earlier block's exposed area stays reachable. The mixed sibling fixture went from 2,720 differing pixels at 1× and 10,880 at 2× to zero at both densities. All 44,800 logical hit points agreed with Chrome 159. Parent and last-child bottom margins, complex empty subtrees, clearance, active floats and some intrinsic-width chains with percentage margins remain open.

[Visible overflow](https://www.w3.org/TR/css-overflow-3/#overflow-properties) lets flex and grid children paint outside the container. Explicit `overflow: visible` also works on ordinary blocks. The [pixel and link tests](../tests/test_visible_overflow.c) check both axes and densities, including clips on an ancestor. A trial that removed all default clipping exposed glyphs across borders in the whitespace reference and broke three local raster checks. Ordinary blocks let their children overflow when a [height constraint](#percentage-heights) makes the box shorter than its contents. Other ordinary blocks without descendant layers still clip at the content edge by default. Full inline ink overflow and scrolling beyond the document bounds remain open.

A link twice as wide as a 50px item should remain visible and clickable out to 100px when overflow is visible. Direct static [grid items](../tests/test_grid_item_overflow.c) and [flex items](../tests/test_column_wrap_ratio.c) without a z-index now preserve that overflow. The checks cover clipping by the item, clipping by an ancestor and occlusion by a later sibling. Positioned descendants that create layers inside an inline flex fragment still have restrictions. In one such case a 50px inline flex container falls back to a full-width block.

The [offline runner](../tests/test_wpt_baseline.c) now passes all 110 pinned pairs at both densities. Eleven flex sizing cases and the formerly skipped media query use the same XML reference. The zero-shrink case first differed by 5,000 pixels at 1× and 20,000 at 2× because a 50px container clipped its second item. Preserving the ancestor clip fixed both images. Mutating one declaration in a temporary copy of each of the 12 pages produced differences at both densities. All eleven flex pages matched their pinned Git blob IDs.

The macOS matrix passed 751 checks across Debug (156), ASan/UBSan (156), atlas Release (153), viewer-disabled Release (121) and desktop XPC (165). Eleven Debug executables reported zero leaked bytes.

### Percentage margins and gaps

[Margins](https://www.w3.org/TR/css-box-3/#margin-properties) accept signed whole percentages from −1,000% to 1,000%. [Gaps](https://www.w3.org/TR/css-align-3/#gap-percent) accept whole percentages from 0% to 1,000%, nonnegative pixel, em and rem lengths and `normal`, which resolves to zero in flex and grid. [Cascade checks](../tests/test_css.c) cover overrides, inheritance and invalid shorthands. Percentages stay unresolved until layout and truncate toward zero at the current zoom. Fractional percentages, vertical writing and full intrinsic sizing remain open.

[Fractional fixed gaps](../tests/test_fractional_gap.c) retain 1/4096 CSS pixel resolution for direct absolute units and fixed `calc()` expressions. Three 10px columns with a 3.5px gap begin at 0, 14 and 27 layout pixels at 100% zoom, then 0, 27 and 54 at 200%. Signed zero is valid. A negative nonzero literal remains invalid even if rounding would yield zero. Flex still accumulates whole layout pixels after zoom. Mixed percentage calculations still round the absolute term.

- [Geometry checks](../tests/test_percent_spacing.c) cover nested inheritance, resize, zoom, float and absolute positioning, flex wrapping, grid tracks and the different rules for an indefinite height. A failed oversized resize preserves the previous layout and memory use. [Pixel and link checks](../tests/test_percent_spacing_paint.c) compare seven layouts at two zoom levels and both canvas densities.
- The [geometry adapter](../tests/test_wpt_flex_geometry.c) checks [percentage-margins-001](../third_party/wpt/css/css-flexbox/percentage-margins-001.html) from the [existing WPT pin](#pinned-reftest-baseline). It compares six items with the fixture’s twelve annotated sizes and checks offsets from the content box at 100% and 200% zoom. The padded row still uses 400px as its margin basis. These checks run without the upstream JavaScript harness.
- The [script paint check](../tests/test_script_paint.c) changes a text-only item’s class in a row with a percentage gap. It verifies the original pixels before the DOM flush and compares the new positive and negative percentage margins against fixed lengths after the flush. The [container test](#sibling-selectors-and-container-classes) extends the same comparison to class changes on a parent.

In temporary fixture copies, changing each margin or annotated dimension individually produced 18 mismatches at each zoom. Independent coordinate calculations matched 6,000 generated flex layouts in all four directions and 3,000 grids with automatic, fixed, minimum or maximum heights in both Debug and ASan/UBSan. Of 5,000 extreme-width sanitizer trials, 1,314 rendered and 3,686 rejected overflowing coordinates. Every rejection preserved the original commands and allocation total and allowed a subsequent resize.

The macOS matrix passed 761 checks across Debug (158), ASan/UBSan (158), atlas Release (155), viewer-disabled Release (123) and desktop XPC (167). The 110 pinned pixel pairs remained green at both densities. Ten Debug executables reported zero leaked bytes.

### Sibling selectors and container classes

The [next-sibling and subsequent-sibling combinators](https://www.w3.org/TR/selectors-4/#adjacent-sibling-combinators) match in document order. In `.active + .bar` the bar must be the next element after its active sibling. In `.active ~ .tail` other elements may intervene. Hidden elements still count. A [staged class change](#staged-document-updates) on an empty or nested element can now update its own layout, descendants and later siblings at the next flush.

- [CSS checks](../tests/test_css.c) cover mixed combinators, sibling links in a different order from storage, invalid selector groups and the 32-compound limit. [Work checks](../tests/test_css_budget.c) cover long sibling lists, cancellation, rollback and retry.
- The [SrvrUI integration test](../tests/test_script_siblings.c) stages a class on a flex row. It checks link order, gaps, a following bar and a later descendant at both sides of a media breakpoint, two zoom levels and both densities. Resetting the class hides the focused link and clears focus. [Mutation tests](../tests/test_script_mutation.c) check selection, edited field values, isolation between realms and failure recovery.
- The offline runner includes [whitespace](../third_party/wpt/css/CSS2/selectors/combinator-002.xht), [newlines](../third_party/wpt/css/CSS2/selectors/combinator-003.xht), [immediate adjacency](../third_party/wpt/css/CSS2/selectors/sibling-selector-001.xht), [comments](../third_party/wpt/css/CSS2/selectors/sibling-selector-002.xht), [intervening text](../third_party/wpt/css/CSS2/selectors/sibling-selector-003.xht) and both orders of mixed combinators in [87](../third_party/wpt/css/selectors/old-tests/css3-modsel-87.xml) and [90](../third_party/wpt/css/selectors/old-tests/css3-modsel-90.xml). Both XML pages use the XHTML namespace. All eleven test and reference files matched their pinned blob IDs. Changing green to red in temporary copies produced differences in all seven cases at both densities.

An independent matcher walked earlier siblings and ancestors from right to left for 3,000 generated selectors. It agreed on all 423,000 element checks in both Debug and ASan/UBSan, including 38,300 matches. In a separate sanitizer sweep, all 21,594 memory limits below the first successful class update preserved the original commands, selection, focus and edited field. Alternating the class 1,000 more times kept memory use stable for each state.

The macOS matrix passed 766 checks across Debug (159), ASan/UBSan (159), atlas Release (156), viewer-disabled Release (124) and desktop XPC (168). All 117 pinned reftests passed at both densities. Nine Debug executables reported zero leaked bytes.

### Attribute selectors and DOM reads

[CSS attribute selectors](https://www.w3.org/TR/selectors-4/#attribute-selectors) match presence, exact values (`=`), whitespace-separated tokens (`~=`), hyphen prefixes (`|=`), prefixes (`^=`), suffixes (`$=`) and substrings (`*=`). Each contributes the specificity of a class. HTML attribute names ignore ASCII case. Values follow the [HTML case rules](https://html.spec.whatwg.org/multipage/semantics-other.html#case-sensitivity-of-selectors). XHTML names and values default to exact comparisons. An `i` or `s` modifier overrides value sensitivity. The parser accepts [escapes in names and values](../tests/test_selector_escape.c). Quoted values may contain UTF-8 and punctuation. [Empty and wildcard namespace prefixes](../tests/test_selector_attribute_namespace.c) work for represented attributes. Bound prefixes remain unsupported.

- [Parser tests](../tests/test_html.c) cover decoded values, duplicate attributes and repeated wrapper tags. The [XML tests](../tests/test_xhtml.c) check name case and the existing 64-attribute limit. [Matcher tests](../tests/test_css.c) cover all operators, modifiers, empty values and malformed selectors. [Budget tests](../tests/test_css_budget.c) check exact work limits, cancellation and long substring searches.
- [DOM tests](../tests/test_script_dom.c) cover string arguments to [getAttribute](https://dom.spec.whatwg.org/#dom-element-getattribute) and [hasAttribute](https://dom.spec.whatwg.org/#dom-element-hasattribute). A missing attribute returns `null` from the getter. An empty attribute returns `""`. A live input edit leaves the source value unchanged. [Class publication](../tests/test_script_mutation.c) checks a missing class becoming present with an empty value, failed publication, retry and a repeated assignment. [Primitive attribute names](../tests/test_script_attribute_coercion.c) use the existing property key conversion, including booleans, safe integers, `null` and `undefined`. Missing arguments still fail. [Class assignments](../tests/test_script_class_coercion.c) apply the same conversion to `className`, `classList` and its `value` property on supported targets. General attribute mutation, object conversion and arbitrary numeric names remain open.
- The [static comparisons](#pinned-reftest-baseline) add [presence](../third_party/wpt/css/CSS2/selectors/attribute-selector-002.xht), [equality](../third_party/wpt/css/CSS2/selectors/attribute-value-selector-001.xht), [hyphen prefixes](../third_party/wpt/css/CSS2/selectors/attribute-value-selector-002.xht), [word tokens](../third_party/wpt/css/CSS2/selectors/attribute-value-selector-003.xht), [HTML case](../third_party/wpt/css/CSS2/selectors/attribute-value-selector-005.html) and [chained conditions](../third_party/wpt/css/CSS2/selectors/attribute-value-selector-006.xht). Substituting a missing attribute in each temporary test copy produced pixel differences at both densities.
- A separate [host adapter](../tests/test_wpt_dynamic_sibling.c) checks the [dynamic sibling fixture](../third_party/wpt/css/CSS2/selectors/dynamic-sibling-combinator-001.xht). The original page is rejected by the static XHTML loader. The adapter removes its script from an in-memory copy, lays out the initial page, then supplies the handler’s class assignment through the test realm. All ten lines stay red until the flush and then match the [green reference](../third_party/wpt/css/CSS2/selectors/dynamic-sibling-combinator-001-ref.xht) at 1× and 2×. Changing each rule separately caught all ten broken chains. The adapter does not implement inline scripts, load events or the `offsetWidth` getter. All ten distinct static and dynamic fixture files matched the pinned Git blob IDs.

An independent model agreed with 15,000 generated HTML and XHTML attribute comparisons in Debug and ASan/UBSan, including 4,447 matches. A sanitizer run interrupted a staged class change and a long attribute read at each of 293 callback polls. All 879 cancellation, document replacement and destruction trials preserved the expected retry or invalidation behavior.

The macOS matrix passed 771 checks across Debug (160), ASan/UBSan (160), atlas Release (157), viewer-disabled Release (125) and desktop XPC (169). All 123 static pixel comparisons and the dynamic sibling adapter passed at both densities. Ten Debug executables reported zero leaked bytes.

### CSS color functions and keywords

The [hue parser](../src/css/hue.c) accepts [HSL and HSLA](https://www.w3.org/TR/css-color-4/#the-hsl-notation) in modern and legacy forms and [HWB](https://www.w3.org/TR/css-color-4/#the-hwb-notation) with space separators. Angles wrap in degrees, gradians, radians or turns. Legacy HSL requires percentages for saturation and lightness. Modern syntax also allows numbers. RGB and hue functions accept scientific notation and treat modern [missing components](https://www.w3.org/TR/css-color-4/#missing) as zero for direct display. Writing `/ none` gives a transparent fill. Omitting alpha gives full opacity.

- The [keyword table](../src/css/named_color.c) matched all 148 opaque [CSS Color 4 names](https://www.w3.org/TR/css-color-4/#named-colors). The [offline test](../tests/test_named_color.c) reads 147 RGB expectations from the pinned [computed color fixture](../third_party/wpt/css/css-color/parsing/color-computed-named-color.html), checks mixed-case spellings and checks `rebeccapurple` separately. It does not execute testharness.js or test CSSOM serialization.
- [Parser checks](../tests/test_hue.c) cover invalid separators, out-of-range channels, huge angles and byte rounding. [Paint checks](../tests/test_alpha_paint.c) compare nested translucent red HSL and blue HWB fills with precomputed opaque references, including scrolling and clipping.
- All 25 new [static pairs](#pinned-reftest-baseline) matched at both densities. Replacing the new colors with red in temporary test copies broke exactly those 25 comparisons at both densities. The gray rectangle check locates the full 192px run before checking every pixel so isolated gray pixels in antialiased text cannot move its origin.

An independent rational arithmetic model checked 12,000 generated HSL and HWB values. The first run found 33 half-byte ties that double precision rounded down. A small rounding guard and [three regression cases](../tests/test_hue.c) address those ties. The direct conversions and all 24,000 generated declarations, including 12,000 more RGB and alpha cases, agreed with the model in both Debug and ASan/UBSan.

The macOS matrix passed 781 checks across Debug (162), ASan/UBSan (162), atlas Release (159), viewer-disabled Release (127) and desktop XPC (171). Eight Debug executables reported zero leaked bytes. The 148 static pixel pairs and the dynamic sibling adapter passed at both densities.

Foreground text still requires opaque colors. Hue and non-alpha HSL/HWB channels accept exponents from −512 to 512. The conversion uses double precision and caps channel magnitudes at 10¹⁰⁰ before percentage scaling. Very large radian angles lose precision. Relative colors, color-space interpolation and wide-gamut output remain open.

### Logical and link selectors

The cascade accepts nested [`:is()`](https://www.w3.org/TR/selectors-4/#matches), [`:where()`](https://www.w3.org/TR/selectors-4/#zero-matches) and [`:not()`](https://www.w3.org/TR/selectors-4/#negation) lists, including child, descendant and both sibling combinators. The first two discard invalid arguments individually. An empty forgiving list matches nothing. An empty or invalid negation invalidates its selector. For example, `p:is(.note,#missing)` beats a later `p.note` even when only `.note` matches. Both `:is()` and `:not()` take the [highest specificity](https://www.w3.org/TR/selectors-4/#specificity-rules) among valid arguments. The entire `:where()` term contributes zero.

[HTML links](https://html.spec.whatwg.org/multipage/semantics-other.html#selector-link) match `:any-link` and `:link` when an `a` or `area` has an `href` attribute, including the empty string. The engine treats [all links as unvisited](https://www.w3.org/TR/selectors-4/#link). It accepts `:visited` but never matches it. Wildcard namespace prefixes work on types and universal selectors, as in `*|div` and `*|*`. Named namespace bindings and hover state remain open.

- [Cascade tests](../tests/test_logical.c) cover root matches, nested structural and attribute selectors, quoted punctuation, invalid branches, specificity and complexity limits. Each list accepts up to 32 entries, each branch up to 32 compounds and nesting up to eight logical functions. Each outer selector has 64 terms shared across its nested selectors. The wrapper itself counts once, as does a universal-only branch. Resource failures propagate even through forgiving lists.
- [Scripted paint and hit testing](../tests/test_script_siblings.c) check links before and after a staged class change, exclusion by a second class and restoration. The active state covers all combinations of 100% and 200% zoom with 1× and 2× backing. [Budget checks](../tests/test_css_budget.c) cover cancellation, exact allowances and growth with sibling count.
- Nine new [static pairs](#pinned-reftest-baseline) passed. Disabling one negation in each temporary test copy broke exactly those nine comparisons at both densities.
- The [offline adapter](../tests/test_wpt_logical.c) reads 52 selector and expected-ID pairs from [basic lists](../third_party/wpt/css/selectors/is-where-basic.html), [nested lists](../third_party/wpt/css/selectors/is-where-not.html) and [complex negation](../third_party/wpt/css/selectors/not-complex.html). It adds a temporary color rule and checks each of six elements. It also checks 12 computed values from [specificity](../third_party/wpt/css/selectors/is-specificity.html), [nested specificity](../third_party/wpt/css/selectors/is-nested.html) and [class changes](../third_party/wpt/css/selectors/selector-specificity.html). Changing each expected ID set separately and disabling `:is()` in each specificity sheet produced the expected failures. The adapter omits one hover query and three font-style checks. It does not execute the harness scripts or implement `querySelectorAll`, `classList` or `getComputedStyle`.

In Debug and ASan/UBSan, a separate set-based model agreed on 155,000 element outcomes from 5,000 generated selector competitions. Canceling a nested class restyle at each of 472 work units and exhausting its budget at each point preserved the old class, layout and memory use. Both runs then retried successfully.

The macOS matrix passed 791 checks across Debug (164), ASan/UBSan (164), atlas Release (161), viewer-disabled Release (129) and desktop XPC (173). All 157 static pairs and the dynamic sibling adapter passed at both densities. All 18 new fixture files matched the pinned upstream bytes. Eight Debug executables reported zero leaked bytes.

### Relational selectors and filtered positions

The [relational pseudo-class](https://www.w3.org/TR/selectors-4/#relational) matches an element when at least one relative selector succeeds from that element. For example, `article:has(> h2 + p)` matches the article when a direct heading child has a paragraph as its next element sibling. An omitted leading combinator starts with descendants. Leading `+` and `~` inspect following siblings. The [matcher](../src/css/css.c) uses the most specific valid argument even when a different branch matched. Invalid arguments reject the list, including a nested `:has()` or a pseudo-element. A forgiving `:is()` or `:where()` inside a branch can discard its own invalid arguments.

[Forward](https://www.w3.org/TR/selectors-4/#the-nth-child-pseudo) and [reverse](https://www.w3.org/TR/selectors-4/#the-nth-last-child-pseudo) positions accept an optional `of` list. For example, `:nth-child(even of :has(span))` counts only siblings with a descendant span. The pseudo-class contributes its own specificity plus the highest selector specificity in the filter. The same list depth, term, compound and work limits apply to both features.

- [Relational tests](../tests/test_has.c) check chained conditions, mixed combinators, hidden descendants, negation, the root, invalid lists and the 32-compound boundary. [Position tests](../tests/test_filtered_nth.c) check filtered ordering and specificity. [Work limits](../tests/test_css_budget.c) cover both passes.
- [Scripted paint](../tests/test_script_has.c) changes a child’s class. Both its parent and preceding link change color after publication. A forced command limit failure leaves the old pixels and links intact. Retry and reversion work at both densities, with the active frame checked at 100% and 200% zoom.
- The [offline adapter](../tests/test_wpt_has.c) checks all 50 expected ID sets in [basic](../third_party/wpt/css/selectors/has-basic.html) and [relative argument](../third_party/wpt/css/selectors/has-relative-argument.html) fixtures by adding a temporary color rule. It compares 2,965 individual element results. Eight [specificity contests](../third_party/wpt/css/selectors/has-specificity.html) preserve selector order and translate PASS and FAIL custom properties into colors. Changing each expected set and each winning declaration separately caused exactly one failure.
- The adapter also checks [computed backgrounds](../third_party/wpt/css/selectors/has-where-computed.html), [similar elements](../third_party/wpt/css/selectors/has-style-sharing-001.html) and class updates involving [negation](../third_party/wpt/css/selectors/invalidation/has-with-not.html) and [shared arguments](../third_party/wpt/css/selectors/invalidation/has-shared-argument-multiple-rules.html). This adapter uses style rules independently of the [script query tests](#dom-selector-queries). It skips harness scripts, element insertion and custom properties. The inline-block example checks computed backgrounds only.
- All nine new [pixel comparisons](#pinned-reftest-baseline) failed at both densities when their selectors were disabled in temporary test copies. The 20 new fixture files match upstream byte for byte, including final blank lines in the attribute, has and not position tests.

An independent model walking forward from each anchor agreed with 12,000 relative selector cases. A second set of 12,000 filtered cases included 1,468 invalid nested relational selectors. Together they covered 744,000 element outcomes in Debug and ASan/UBSan. Interrupting a combined restyle at each of 352 work units, first by cancellation and then by budget exhaustion, preserved the published frame, class and memory use. Both retries succeeded. A separate sanitizer run exercised 450 insufficient memory allowances before a successful update and reversal.

The macOS matrix passed 811 checks across Debug (168), ASan/UBSan (168), atlas Release (165), viewer-disabled Release (133) and desktop XPC (177). All 166 static pixel pairs and the dynamic sibling adapter passed at both densities. Ten Debug executables reported zero leaked bytes.

### DOM selector queries

The experimental script host exposes `document.documentElement` and [querySelector](https://dom.spec.whatwg.org/#dom-parentnode-queryselector) on documents and elements. The first matching element in tree order wins. [matches](https://dom.spec.whatwg.org/#dom-element-matches) tests the receiver, and [closest](https://dom.spec.whatwg.org/#dom-element-closest) starts with that same element before checking its ancestors. [Scope](https://www.w3.org/TR/selectors-4/#the-scope-pseudo) stays fixed during the search. Single-element queries reuse live wrappers and return `null` on a miss.

- [Static lists](../tests/test_script_query_all.c) from [querySelectorAll](https://dom.spec.whatwg.org/#dom-parentnode-queryselectorall) on a document or element retain membership and tree order across staged class changes and publication. A fresh query sees pending edits. The list exposes `length`, indexed reads and `item()`. Missing entries give `undefined` by index and `null` through `item()`. A [grid repaint test](../tests/test_query_all_paint.c) checks link targets and pixels before publication, after flush, after failed flush and after restoration.
- [Binding tests](../tests/test_script_selectors.c) cover linked tree order, identity, scoped matching, invalid selectors, pending updates and rollback. The interruption sweep cancels, destroys or replaces the document at each of 335 poll positions. A staged query over 1,000 siblings fits a 128 KiB realm.
- The [offline adapter](../tests/test_wpt_query.c) checks the document case from [scope-selector](../third_party/wpt/css/selectors/scope-selector.html) and three direct expectations from the basic relational fixture. It checks all 50 ordered lists from the two relational fixtures directly through `main.querySelectorAll()`, including 136 entries by index and by `item()`. It also checks 50 first matches and 2,965 individual element matches. Swapping two noninitial entries in each of two lists caused exactly those two checks to fail. Local scripts exercise the binding without running the upstream harness. Altering each list independently triggered a failure.
- The [rendering test](../tests/test_query_paint.c) selects a nested element, finds its flex container and changes the class. It checks the old frame before flush, the reversed links and gaps at 100% and 200% zoom, and restoration at both backing densities.

Direct calls require a string in the supported CSS subset. Invalid selectors raise a catchable `SyntaxError` and missing arguments or detached methods raise `TypeError`. Exhausting a resource limit stops execution. General string conversion, full DOM exceptions, list iteration methods, fragments and shadow trees remain outside this subset. The ordinary viewer still runs no page scripts.

The macOS matrix passed 826 checks across Debug (171), ASan/UBSan (171), atlas Release (168), viewer-disabled Release (136) and desktop XPC (180). Ten Debug executables reported zero leaked bytes. A separate combined selector and staged update completed in 1,432 steps under Debug and ASan/UBSan. One fewer step and 179 insufficient memory allowances left the published state intact.

### CSS visibility

The [visibility property](https://www.w3.org/TR/css-display-3/#visibility) defaults to `visible` and inherits. A hidden element keeps its place in layout. A visible descendant can still paint and receive pointer hits within ancestor clips. Hidden controls and links leave keyboard navigation. Hidden text remains available through DOM `textContent` and drops out of Find, selection and copying. The [rendered text rules](https://html.spec.whatwg.org/multipage/dom.html#rendered-text-collection-steps) allow visible descendants inside a hidden block. `collapse` and its special flex and table behavior remain open.

- [Cascade tests](../tests/test_visibility.c) check inheritance, invalid values, importance, `initial`, `inherit`, `unset` and viewport changes. [Flow tests](../tests/test_visibility_flow.c) check whitespace, image fallback, checkbox and image spacing, hit testing and selection when two nodes exchange visibility.
- The [scripted paint test](../tests/test_visibility_paint.c) hides and restores a flex panel. The following block stays in place and the middle link stays active. A positioned overlay case checks clicks through the hidden border and clipping of a visible child at 100% and 200% zoom on both backing densities. Two separate cases check canvas background propagation.
- The [pinned comparison](#pinned-reftest-baseline) checks a visible descendant with its own overflow clip. Both pages use visibility, so the runner checks the reference for the retained line, green and black ink, blue border and absence of red. Removing the visible override, revealing the parent, removing the hidden line or applying `display: none` to the parent in separate temporary copies each failed at both densities.

The Debug and viewer-disabled Release renderers each matched Chrome for Testing 159.0.8154.6 on all 1,819,584 pixels across three 864 × 702 pages. Each page tried all 243 combinations of `visible`, `hidden` and `inherit` on a flex container and its four children. The variants included reversed flow, item ordering, relative offsets and clipping. The engine’s selectable text matched Chrome’s `innerText` for 4,096 inline and 7,776 mixed block and inline cases at a wide width. All cases also laid out at 11px. Debug and ASan/UBSan gave identical text results.

A separate scripted update retained the published links, selection, focus and memory use through eight insufficient command limits and 183 insufficient memory allowances. Retrying hid the selected link and kept its text readable from the DOM while excluding it from Find. Reversing the update restored the link and Find result. Both Debug and ASan/UBSan passed.

The macOS matrix passed 841 checks across Debug (174), ASan/UBSan (174), atlas Release (171), viewer-disabled Release (139) and desktop XPC (183). All 167 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Absolute CSS lengths

The [absolute units](https://www.w3.org/TR/css-values-4/#absolute-lengths) share a fixed scale of 96 CSS pixels per inch. The [parser](../src/css/absolute.c) accepts case-insensitive `px`, `in`, `cm`, `mm`, `Q`, `pt` and `pc` with up to six fractional digits and additional trailing zeroes. A leading dot is allowed. Exponent notation for lengths and general subpixel layout remain open. Sizes, margins, padding, borders, offsets, indentation, gradient lengths, flex bases, fixed grid tracks and fonts round to the nearest CSS pixel before zoom. [Fixed gaps](#percentage-margins-and-gaps) retain fractional precision. Signed lengths round halfway cases away from zero. Absolute line heights retain thousandths. [Media queries](#width-media-queries) keep the full fraction.

- [Parser tests](../tests/test_absolute.c) cover precision, suffixes and integer bounds. [Style tests](../tests/test_absolute_style.c) check shorthand validation, inheritance, repeated tracks and fractional media thresholds at eleven zoom levels.
- The [offline adapter](../tests/test_wpt_absolute.c) checks all seven width and height comparisons in the [pinned fixture](../third_party/wpt/css/css-values/absolute-length-units-001.html). It also requires 96px computed sizes and checks layout at 100% and 200% zoom. It reads internal styles without running the upstream JavaScript. Changing each width separately made the corresponding comparison fail. Halving the width in each quarter-millimeter reftest produced 5,000 differing pixels at 1× and 20,000 at 2×.
- [Pixels and link targets](../tests/test_absolute_paint.c) cover both densities, fractional breakpoints, mixed units and centered boxes including clipped overflow. A positioned wrapper separates the absolute link from its flex sibling. The [direct child case](#absolute-children-of-flex-and-grid-containers) also runs without the wrapper.

A comparison with Chrome for Testing 159.0.8154.6 found 10,884 differing pixels on a page of centered flex items. Substituting equivalent integer pixel declarations produced the same differences. The layout pass now snaps centered half-pixel positions toward the greater coordinate, including on reversed axes. A 29px item in an 80px grid track starts at 26px. After the correction the seven 864 × 720 pages matched on all 4,354,560 pixels. They cover mixed units, flex rows and columns, grid tracks, positioned children, clipping and sharp gradient transitions. Reversed row and column comparisons also matched.

The macOS matrix passed 861 checks across Debug (178), ASan/UBSan (178), atlas Release (175), viewer-disabled Release (143) and desktop XPC (187). All 169 static pairs passed at both backing densities. Ten Debug executables reported zero leaked bytes.

### Absolute children of flex and grid containers

Ordinary absolutely positioned blocks and links now leave the surrounding [flex layout](https://www.w3.org/TR/css-flexbox-1/#abspos-items) or [grid layout](https://www.w3.org/TR/css-grid-1/#abspos-items) intact. They take no space in line breaking, automatic placement, gaps or the container's natural height. A positioned child paints with [order zero](https://www.w3.org/TR/css-display-3/#order-property). The existing [immediate containing block limit](#positioning-and-stacking) still applies. Direct images, form controls and line breaks still select ordinary flow. Explicit grid line placement remains open.

- [Geometry tests](../tests/test_abs_items.c) check horizontal stretch, percentage widths, bottom offsets after wrapping, reversed axes, ordering, empty containers and failed reflow. Where both insets on an axis are automatic, flex aligns a single fixed-size child in its content box. A positioned grid with automatic lines uses its padding edges.
- [SrvrUI tests](../tests/test_abs_items_paint.c) check every pixel and logical link target at 100% and 200% zoom with 1× and 2× backing. They cover clipping, equal-level overlaps and a script that returns a child to normal flow and then positions it again. The old frame stays visible until the DOM flush.
- Removing `position: absolute` from a temporary copy of the [pinned flex case](../third_party/wpt/css/css-flexbox/flexbox_order-abspos-space-around.html) changed 27,347 pixels at 1× and 108,921 at 2×. Removing `justify-content: space-around` alone changed 25,212 and 100,490 pixels. The original pair passed at both densities.

Chrome for Testing exposed 1,443 differing pixels in reversed columns using `space-around`. Layout now rounds symmetric distribution offsets in physical coordinates. In a 24px reversed column with two children of 8px and 6px and a 4px gap, they start at 15px and 2px. A 7px absolute child starts at 9px. A single 11px item in a 100px row starts at 45px under either `space-around` or `space-evenly`. After the change, ten 864 × 720 pages covering 1,920 flex and grid containers matched across all 6,220,800 pixels. Cases included signed margins, mixed orders, independent insets, reverse wrapping and multiple overlapping children.

The macOS matrix passed 871 checks across Debug (180), ASan/UBSan (180), atlas Release (177), viewer-disabled Release (145) and desktop XPC (189). All 170 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Opposing insets and automatic height

An [absolutely positioned block](https://www.w3.org/TR/CSS22/visudet.html#abs-non-replaced-height) with `height:auto` and both `top` and `bottom` set now fills the remaining height inside the parent’s padding box. This also works when a later in-flow child determines the parent’s height. [Minimum and maximum sizes](https://www.w3.org/TR/CSS22/visudet.html#min-max-heights) constrain the result before automatic margins share any remaining space. With two automatic margins a vertical deficit is shared, while horizontal overflow goes to the right in the supported left-to-right layout. Replaced images keep their own sizing rules.

- [Layout tests](../tests/test_inset_height.c) check simultaneous width and height constraints, signed margins, zero space, nested flex and grid alignment, selection, Find and failed reflow. [SrvrUI tests](../tests/test_inset_height_paint.c) compare pixels and link targets at 100% and 200% zoom with both canvas densities. They cover clipped descendants, overlapping equal-level layers and a scripted change to the parent height.
- The [XHTML adapter](../tests/test_wpt_inset_height.c) checks two unchanged WPT documents at both zoom levels. In a 288px container the [automatic height](../third_party/wpt/css/CSS2/positioning/absolute-non-replaced-height-011.xht) produces a 96px band starting at 96px. The [48px maximum](../third_party/wpt/css/CSS2/positioning/absolute-non-replaced-max-height-011.xht) moves its top to 120px. The upstream references depend on external PNGs, so these are separate geometry checks. Changing the bottom inset to half an inch in temporary copies failed both checks at both zooms.
- The [two-axis reftest](../third_party/wpt/css/CSS2/positioning/absolute-non-replaced-width-027.xht) uses the unmodified [green square reference](../third_party/wpt/css/CSS2/reference/ref-filled-green-100px-square.xht). Removing the bottom inset exposed 1,089 red pixels at 1× and 4,356 at 2×. Removing the automatic margins or lowering the maximum height also failed the comparison.

The original four 864 × 720 pages had 594,662 differing pixels against Chrome for Testing across 384 containers. Another four pages exposed 31,508 differences from horizontal auto margins. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched all 9,953,280 pixels across 16 pages. The eight additional pages covered overlapping layers under a parent with an explicit stacking level or with nonnegative child levels.

The macOS matrix passed 886 checks across Debug (183), ASan/UBSan (183), atlas Release (180), viewer-disabled Release (148) and desktop XPC (192). All 171 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Stacking contexts

A positioned parent with `z-index:auto` participates at level zero and lets its positioned descendants join the outer [stacking context](https://www.w3.org/TR/CSS22/visuren.html#propdef-z-index). A numeric zero creates a new context. That distinction determines whether a negative child appears behind the parent’s background and whether a positive child can cover a later sibling. The engine handles [painting order](https://www.w3.org/TR/CSS22/zindex.html#painting-order) for its block layers, including numeric levels on static flex and grid items. General inline positioning, transform and opacity contexts and separate float painting phases remain open.

- The [cascade](../tests/test_css.c) accepts signed 32-bit integers, clamping larger magnitudes at the bounds after validating the token. `auto`, `inherit`, `initial` and `unset` are distinct from numeric input. All fourteen pinned stacking pairs matched the [reference](../third_party/wpt/css/CSS2/reference/ref-filled-green-100px-square.xht). Changing the competing levels in temporary copies made all fourteen fail by 10,000 pixels each at 1× and 40,000 at 2×.
- [Layer tests](../tests/test_stacking.c) check balanced ranges, replay of ancestor clips, low command and memory limits and failed builds. [SrvrUI tests](../tests/test_stacking_paint.c) cover negative and positive descendants, source order, nested clips and a scripted switch between automatic and numeric zero. They compare pixels and link targets at 100% and 200% zoom with 1× and 2× backing. A positioned link below an empty parent now extends the interactive and scrollable document height.
- Four 864 × 720 pages initially differed from Chrome for Testing on 112,852 pixels. Either giving each parent `z-index:0` or changing negative levels to zero removed every difference. After the stacking correction the original cases also matched. Four additional pages probe overlapping nested positioned children with automatic and numeric levels, mixed clipping, signed extremes and deferred heights. Across 24 pages, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched all 14,929,920 pixels.

The macOS matrix passed 891 checks across Debug (184), ASan/UBSan (184), atlas Release (181), viewer-disabled Release (149) and desktop XPC (193). All 185 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Percentage insets

The [four physical inset properties](https://www.w3.org/TR/css-position-3/#insets) now accept signed percentages from −1000% through 1000% in increments of 0.01%. The `inset` shorthand takes one to four values in top, right, bottom, left order. [Cascade tests](../tests/test_css.c) cover mixed units, invalid declarations, priority and inheritance. A child inherits a percentage unchanged and resolves it against its own containing block. A font-relative length instead passes down its computed pixel value.

- [Layout tests](../tests/test_inset_percent.c) cover relative block, flex and grid items, nested offsets, rounding and failed reflow. In an absolute containing block with a 104 × 56 padding box, a 25% horizontal inset moves the child by 26px and a vertical one by 14px. When both margins are automatic, resolving the fractional offsets before snapping the center avoids a one-pixel shift.
- [SrvrUI tests](../tests/test_inset_percent_paint.c) compare pixels and link targets with mixed units, clipping and scripted resizing at 100% and 200% zoom and both backing densities.
- The two inherited percentage pairs pass against their [shared reference](../third_party/wpt/css/CSS2/positioning/left-offset-percentage-002-ref.xht). Replacing the inherited value with 50px in temporary copies exposed 10,000 differing pixels each at 1× and 40,000 at 2×. Four more unchanged WPT inputs use external images in their references. The [geometry adapter](../tests/test_wpt_inset_percent.c) checks all four sides at both zoom levels separately. Changing 50% to 25% failed each of those checks.

The first 384 absolute boxes differed from Chrome for Testing on 692,926 pixels. Further cases with fractional insets and two automatic margins exposed another 4,535 differing pixels. Across 16 pages and 1,536 containers, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched all 9,953,280 pixels after the fixes. The engine still uses integer layout coordinates. The [positioned ancestor follow-up](#wider-grids-and-positioned-descendants) addresses intervening static wrappers in ordinary block flow.

The macOS matrix passed 906 checks across Debug (187), ASan/UBSan (187), atlas Release (184), viewer-disabled Release (152) and desktop XPC (196). All 187 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Percentage heights

[`height`](https://www.w3.org/TR/CSS22/visudet.html#the-height-property), [`min-height` and `max-height`](https://www.w3.org/TR/CSS22/visudet.html#min-max-heights) accept 0% through 1000% in increments of 0.01%. With a 52px content height and 2px padding on each side, 50% gives an in-flow child 26px and a direct absolute child 28px. For an ordinary block with an [indefinite containing height](https://www.w3.org/TR/css-sizing-3/#percentage-sizing), even `height:0%` behaves as `auto`. An absolute child uses the final padding box even when a later sibling supplies its height.

- [CSS tests](../tests/test_css.c) cover signed zero, invalid values, inheritance, precedence and media changes. [Layout tests](../tests/test_percent_height.c) check 56 cases measured in Chrome for Testing plus nested constraints, fixed grid rows, definite flex containers and rollback after an oversized reflow. On a 55px parent, a bottom-aligned 50% child paints from y=28 to y=55. Rounding its height independently would put the top one pixel too high.
- [Image tests](../tests/test_image.c) check automatic widths with definite and indefinite heights. [SrvrUI tests](../tests/test_percent_height_paint.c) check pixels and link targets before, during and after scripted resizing at 100% and 200% zoom with 1× and 2× backing.
- Replacing the percentages with 50% in temporary copies made all five new static pairs fail at both densities. Four other pinned tests use external image references. The [geometry adapter](../tests/test_wpt_percent_height.c) checks that the blue and orange squares measure 96px on each side at 100% zoom and 192px at 200%. Changing 50% to 25% failed all four comparisons at both zooms. The minimum and maximum fixtures retain upstream mixed indentation on line 6 to preserve their Git blob IDs.

The first 384 cases differed from Chrome for Testing on 560,800 pixels. Using equivalent lengths in place of percentages removed all differences. Odd containing heights exposed 4,220 further differences in bottom anchoring and centering. The final comparison also covers nesting, flex and grid items, border-box sizing and mixed percentage offsets. Across 20 pages with 1,920 containers, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched all 12,441,600 pixels.

The width-only layout API still lacks a viewport height for root percentages. Implicit grid tracks, flex items resized after child layout and accumulated subpixel geometry across nested boxes still need work.

The macOS matrix passed 921 checks across Debug (190), ASan/UBSan (190), atlas Release (187), viewer-disabled Release (155) and desktop XPC (199). All 192 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Fractional percentage widths

[`width`, `min-width` and `max-width`](https://www.w3.org/TR/css-sizing-3/#percentage-sizing) now accept percentages from 0% through 1000% in steps of 0.01%. For 96px of content with 4px padding on each side, 37.5% gives an in-flow child 36px and an absolute child 39px. [Layout](../src/layout/layout.c) snaps each edge separately. Two 50% items in a 103px flex row now stay on one line, with a 52px left box and a 51px right box. Reversing the row exchanges their positions and widths.

- [Cascade tests](../tests/test_css.c) cover fractional and whole percentages, signed zero, invalid overrides, media rules and inherited minimums. [Geometry tests](../tests/test_percent_width.c) cover normal and reverse flex lines, clipping boundaries, border-box sizing, grid, floats and rollback after a layout overflow. [Image](../tests/test_image.c) and [control](../tests/test_ch_width.c) tests check both zoom levels. [SrvrUI tests](../tests/test_percent_width_paint.c) check pixels and link targets while script widens a parent by one pixel and restores it.
- The [WPT geometry adapter](../tests/test_wpt_percent_width.c) checks four unchanged CSS2 inputs with PNG references. They test whole percentages on [normal](../third_party/wpt/css/CSS2/normal-flow/width-percentage-001.xht) and [absolute](../third_party/wpt/css/CSS2/normal-flow/width-percentage-002.xht) boxes, [minimum](../third_party/wpt/css/CSS2/normal-flow/min-width-percentage-001.xht) and [maximum](../third_party/wpt/css/CSS2/normal-flow/max-width-percentage-001.xht) widths. The two squares must each measure 96px across at 100% zoom and 192px at 200%. In temporary copies, 50.00% preserved the match while 37.5% and 25% failed every case at both zooms. The minimum-width fixture retains the mixed indentation on line 6 from upstream.
- The [station guide](../examples/almanac/stations.html) exposed a test that truncated the width of its centered 94% cards. The [corpus test](../tests/test_corpus.c) now checks the 3% and 97% edges independently. At a 599px viewport, the card content runs from x=57 to x=542. The centered 620px main column starts at x=13 in a 645px viewport. Debug and ASan/UBSan both passed the 25,012-layout reading sweep across 481 widths and 13 zoom levels.

The initial four pages differed from Chrome for Testing on 652,838 pixels. Equivalent lengths produced identical images. Odd widths exposed another 611,080 differing pixels for fractional percentages and 2,452 for whole percentages. Eight pages of flex rows revealed 224,712 differences, including premature wrapping from rounding each item independently. The complete comparison includes mixed percentage offsets, floats and automatic margins. Across 32 pages with 3,072 containers, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched all 19,906,560 pixels. This leaves general subpixel layout and rounding after flex redistribution open.

The macOS matrix passed 936 checks across Debug (193), ASan/UBSan (193), atlas Release (190), viewer-disabled Release (158) and desktop XPC (202). All 192 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Percentage flex bases

The [CSS parser](../src/css/css.c) accepts fractional percentages in both `flex` and `flex-basis`. [Flex layout](https://www.w3.org/TR/css-flexbox-1/#flex-basis-property) uses the definite inner main size of the container. In a column with an indefinite height, even 0% selects content sizing and overrides the item's declared height. A zero length stays definite.

- [Cascade tests](../tests/test_css.c) check signed zero, precision limits, inheritance, priority and invalid shorthands. [Geometry tests](../tests/test_flex_percent.c) check wrapping, reversal, border-box sizing, constraints and nested heights. Two 50% items fit in a 103px column. Their heights are 52px and 51px in physical order, including their 100%-height children.
- [SrvrUI tests](../tests/test_flex_percent_paint.c) compare full frames, stride padding and link targets as JavaScript changes the main size from 103px to 104px and back. They check all four directions with and without wrapping at two zoom levels and both backing densities.
- Five unchanged files matched the [WPT pin](#pinned-reftest-baseline). Temporary changes to the two new column bases broke just those two pixel comparisons, each by 25,000 pixels across both densities. The three row references now use text-bearing inline blocks. Across both densities, the initial differences of 255,660, 255,660 and 101,598 pixels fell to zero. Changing just the flex bases to 12.5% in temporary copies produced 192,657, 192,657 and 69,995 differing pixels. The [geometry adapter](../tests/test_wpt_flex_geometry.c) checks the four colored items in [fixed](../third_party/wpt/css/css-flexbox/flexbox_flex-0-0-Npercent.html), [flexible](../third_party/wpt/css/css-flexbox/flexbox_flex-0-1-Npercent.html) and [shrinking](../third_party/wpt/css/css-flexbox/flexbox_flex-0-1-Npercent-shrink.html) rows. Changing each basis to 12.5% in temporary copies broke all 24 item checks across the two zoom levels.

Chrome for Testing initially differed by 736,704 pixels in rows with fractional bases, 371,616 in columns with fractional bases and 27,504 in columns with whole percentages. The expanded comparison used 36 pages with 3,456 containers, including equivalent pixel lengths, border-box items, gaps and line breaks. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched all 22,394,880 pixels. Descendants still use the height before any later flex growth or shrinkage.

The macOS matrix passed 946 checks across Debug (195), ASan/UBSan (195), atlas Release (192), viewer-disabled Release (160) and desktop XPC (204). All 194 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Fractional flex factors

The [flex sizing algorithm](https://www.w3.org/TR/css-flexbox-1/#resolve-flexible-lengths) allows a line to keep some free space or overflow. With two 8px bases in 80px, grow factors of 1 and 0.25 and a 12px maximum on the first item, the second item grows by 16px. Its factor applies to the original 64px of free space. The remaining 44px can go to auto margins or justification.

- The [CSS tests](../tests/test_css.c) check shorthand expansion, signed zero, leading dots, inheritance, priority and invalid overrides. The parser accepts four decimal places and extra trailing zeros. Exponents remain unsupported.
- The [geometry checks](../tests/test_flex_factor.c) cover unequal shrink weights, partial fills, wrapping, delayed growth, limits and half-pixel edges. The [large-weight test](../tests/test_flex_sizing.c) compares 50 items at 300% zoom with both 32767 and 32766.9999 shrink factors. The product of the deficit and cumulative weight exceeds 64 bits. Reflow failure still preserves the previous commands and memory use.
- [SrvrUI checks](../tests/test_flex_factor_paint.c) compare pixels and link targets for partial growth, clipped overflow and wrapped lines. A scripted class change switches the first factor from 0.25 to 0.75 and back. The view keeps the old geometry until each flush. All four directions run at both zoom levels and densities.
- The new [growth](../third_party/wpt/css/css-flexbox/flex-grow-006.html), [partial growth](../third_party/wpt/css/css-flexbox/flex-grow-007.html) and [partial shrinkage](../third_party/wpt/css/css-flexbox/flex-shrink-008.html) pairs match their pinned Git blobs. Changing one factor per page in temporary copies broke exactly those three comparisons, by 18,750, 2,500 and 12,500 pixels across the two densities.

The fractional pass checks the sum of active weights and stops if it exceeds 64 bits. It allows at least 64 passes per line and limits further scans to a total of 1,048,576 item visits per loop phase. Whole-number factors retain the sorted sizing pass. Debug and ASan/UBSan each matched an independent rational model on 12,000 fractional and 12,000 whole-number lines with varying constraints, bases and directions.

The initial Chrome for Testing comparison found 508,608 differing pixels for growth and 315,360 for shrinkage on pages where the factors summed to at least one. Partial fills and limits exposed another 1,134,144 differences. Odd container sizes also exposed 9,216 differences in whole-number growth on reversed axes and shrinkage on forward axes. Rounding the physical edge fixes both cases. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on all 29,859,840 pixels across 48 pages with 4,608 containers.

The macOS matrix passed 956 checks across Debug (197), ASan/UBSan (197), atlas Release (194), viewer-disabled Release (162) and desktop XPC (206). All 197 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

### Percentage grid tracks

The [track sizing rules](https://www.w3.org/TR/css-grid-1/#track-sizing) measure percentages against the content box before subtracting gaps. In a 100px container with three 4px gaps, `20% 10px 1fr 2fr` leaves 58px for the last two columns. At 100% zoom those columns occupy 19px and 39px. At 200% they occupy 39px and 77px.

- The [CSS tests](../tests/test_css.c) cover signed zero, repeated groups, invalid overrides, importance and the 1,000% limit. The internal style stores 32-bit track values, adding 32 bytes per style. Only grid declarations allocate track arrays in the cascade's temporary arena.
- The [geometry tests](../tests/test_grid_percent.c) check both axes, constraints, padding, borders, nested percentages, alignment, clipping boundaries and overflow. A reflow beyond the coordinate limit leaves the prior layout, text selection and memory usage intact. [SrvrUI tests](../tests/test_grid_percent_paint.c) check the pixels and link targets of six clipped cells as a script resizes the grid and restores it, at two zoom levels and both densities.
- The [WPT geometry adapter](../tests/test_wpt_grid_percent.c) reads all 48 annotated widths and heights from the [original input](../third_party/wpt/css/css-grid/layout-algorithm/grid-percentage-tracks-container-margin-border-padding-001.html). It inserts the [pinned stylesheet](../third_party/wpt/css/support/grid.css) at its link and checks positions relative to each grid’s content box. All eight margin, padding and border combinations passed at 100% and 200% zoom. Changing just the row percentages or just the column percentages in temporary copies broke all 96 item comparisons in each run. This is a static geometry check outside the pixel baseline. It does not execute the upstream harness.

The first comparisons with Chrome for Testing found 1,343,686 differing pixels for percentage columns, 1,279,906 for mixed columns and 279,120 for percentage rows alone. Eight more alignment pages exposed a 466-pixel difference in `space-around`. In a 74px grid with 2px gaps and tracks of 12.5%, 37.5% and 25%, computing the shared spacing once places the middle track at 18px. Keeping a 5px gap at 7.5px through alignment also preserves the middle track’s 68px start in the existing 150% zoom test.

[Grid percentage items](../tests/test_grid_item_percent_area.c) resolve simple percentage widths, heights and their limits against the [grid area](https://www.w3.org/TR/css-grid-1/#grid-areas) before snapping. A 65px grid with two equal columns and a 4px gap gives each item a 30.5px basis. A 60% first item ends at 18px, including with a matching minimum. Tests cover first and later tracks, spans, borders, alignment, descendants, paint and links at both 100% and 200% zoom. Replaced items, ratio sizing and auto margins retain their separate paths.

The December 24 follow-up cleared the last ten mismatches in 33,928 track cases against Chrome 159. A separate 648-case sweep at two zoom levels reduced 356 edge mismatches to two. Both centered a half-height item over the last two rows of a 100 × 79px three-track grid. At 100% zoom the engine started at y=39 instead of y=40. Both ended at y=66.

The next pass computed a common fraction unit, carried the remainder across weighted tracks and centered the item using its quantized size. Both cases now match. The [percentage-area tests](../tests/test_grid_item_percent_area.c) protect this alignment. The larger 3,888-case sweep also matched at both zoom levels. In a separate 480-case sweep at 2× density, the number of cases with different physical edges fell from 448 to zero at 100% zoom and from 436 to zero at 200% zoom. These comparisons measure rectangle edges.

[Grid density tests](../tests/test_grid_density.c) check actual paint, clipping, scroll, partial repaint and link hits. In a 65px grid with a 4px gap and two equal tracks, rounding each edge before doubling the backing size displaced eight narrow strips. Keeping fractional offsets until paint eliminated all 1,664 differing pixels in the 2× limits fixture and preserved its exact 1× result. Text, intrinsic images and widgets still use integer logical geometry.

An independent rational model found 1,128 discrepancies among 12,000 generated grid axes. Overflowing rows used rounded gaps for placement even when sizing had kept the fractional gaps. The [regression test](../tests/test_grid.c) checks that a third 50% row with 10% gaps starts at 65px in a 54px container. Debug and ASan/UBSan matched all 12,000 cases after the correction. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on all 24,883,200 pixels across 40 pages with 3,840 grids.

The initial macOS matrix passed 971 checks across Debug (200), ASan/UBSan (200), atlas Release (197), viewer-disabled Release (165) and desktop XPC (209). After the gap correction, 11 related checks passed again in each configuration, including the 197 static pairs at both densities. Ten Debug executables reported zero leaked bytes.

The initial implementation used content heights for percentage rows in auto-height containers. The [implicit track pass](#implicit-grid-tracks) now resolves those percentages again when every row has a track definition.

### Flexible grid tracks

Both axes accept [fractional weights](https://www.w3.org/TR/css-grid-1/#fr-unit), including zero and repeated groups. In a 100px grid with no gaps, `.25fr .5fr` uses 25px and 50px and leaves 25px for alignment. [Track sizing](https://www.w3.org/TR/css-grid-1/#algo-flex-tracks) keeps fractional edges until placement. When row heights depend on content, the largest measured contribution per fraction sets the intrinsic size. Under a height constraint, rows that reach their measured minimum keep it as the other rows divide the remaining space.

- [Parser tests](../tests/test_css.c) cover precision, upper bounds, zero, invalid overrides and repeats. [Layout tests](../tests/test_grid_fr.c) cover both axes, implicit rows, height constraints, alignment, overflow and rollback. [SrvrUI tests](../tests/test_grid_fr_paint.c) check clipped paint and link targets across a scripted resize and restore at both zoom levels and display densities.
- Two original grid item reftests join the pixel baseline. Before the change each differed by 50,000 pixels across both densities. Replacing the equal rows with `3fr 1fr` in temporary copies still produced 25,000 differences per test. A separate [geometry adapter](../tests/test_wpt_grid_fr.c) reads the three width assertions in the [original fractional grid test](../third_party/wpt/css/css-grid/grid-tracks-fractional-fr.html) and checks widths of 202px, 198px and 200px and their positions at 100% and 200% zoom. Changing the factors to `1fr 2fr 3fr` broke all six comparisons. The adapter does not run the JavaScript harness.

Four pages with decimal column factors initially differed from Chrome for Testing by 988,499 pixels. Four pages with whole-number flexible rows differed by 238,493. An auto-height grid with `.5fr 1.5fr` and content heights of 2px and 13px exposed a rounding issue. WebKit measured a 17.328125px grid with rows of 2.15625px and 13px. Retaining the intrinsic height in 1/64px units through redistribution preserves the second row’s minimum. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on 27,371,520 pixels across 44 pages with 4,224 grids.

An independent rational model matched all 12,000 generated grid axes in Debug and ASan/UBSan. The macOS matrix passed 986 checks across Debug (203), ASan/UBSan (203), atlas Release (200), viewer-disabled Release (168) and desktop XPC (212). All 199 static pairs passed at both densities. Ten Debug executables reported zero leaked bytes.

Automatic content minima in fully definite grids, intrinsic column sizing and laying out descendants again after measured rows grow remain open.

### Grid track minimums

A bare `1fr` has the same [automatic minimum](https://www.w3.org/TR/css-grid-1/#min-size-auto) as `minmax(auto,1fr)`. When only 16px is available, a single item containing a 46px square can expand both tracks to 46px. Explicit zero minimums or scrollable overflow let the tracks shrink. Simple automatically placed items can contribute fixed sizes, text and block children. A temporary measurement pass for definite flexible rows leaves percentage descendants free to resolve against the final row. Numbered placement, spans and complex nested formatting contexts have separate limits.

With a fixed upper limit such as `minmax(auto,30px)`, the same 46px child can raise the track to 30px. The child can overflow it. The fixed limit also constrains the automatic minimum in this case. Adding that syntax and sizing reduced mismatches from 296 to zero in 600 Chrome comparisons with min-content controls. All 3,360 additional fixed-limit comparisons matched.

[Intrinsic upper limits](../tests/test_grid_intrinsic_tracks.c) can follow fixed lengths or intrinsic lower limits. A `minmax(min-content,max-content)` column can grow from the longest word to the full line. A fixed lower limit can exceed the content width. With fixed minimums, 600 Chrome comparisons went from 596 failures to zero. Clamping stretched items after row sizing resolved the remaining 66 height mismatches in another 3,360 comparisons. Changing 10px minimums to 14px in temporary copies of the two flexible WPT inputs produced two column and fourteen row mismatches across both zoom levels.

For paired intrinsic limits, mismatched widths dropped from 1,225 to zero across 1,600 comparisons. The engine used a synthetic six-pixel monospace advance. Heights still differed in 394 cases with Chrome's default line height, and 82 with a fixed 10px line height. The width results do not establish identical wrapping or font metrics.

Across 480 row and column comparisons with Chrome, mismatches dropped from 344 to zero. A further 3,360 cases checked overflow, edges, margins, constraints and percentages. Ten differed by one pixel when 60% resolved against an already rounded track. The [fractional track](../tests/test_grid_fr_paint.c) and [minmax](../tests/test_grid_minmax_paint.c) paint fixtures now exercise both automatic and explicit zero minimums. In the 100px fractional example Chrome assigned the two flexible columns 4px and 40px. The previous 24px and 24px expectation applies when the last track has a zero minimum.

Both axes support [`minmax()`](https://www.w3.org/TR/css-grid-1/#funcdef-grid-template-columns-minmax) with a fixed or percentage minimum and a flexible maximum. In 100px, `minmax(60px,1fr) minmax(30px,1fr) 1fr` gives 60px, 30px and 10px. The [fraction calculation](https://www.w3.org/TR/css-grid-1/#algo-find-fr-size) holds the first track at 60px, then finds that dividing the remaining 40px equally would undersize the second track. A track whose share exactly meets its minimum stays flexible. This distinction matters with weights totaling less than one.

- The [CSS tests](../tests/test_css.c) check repeated groups, invalid overrides, signed zero and cascade priority. Inline minimum arrays add 64 bytes per style and each grid axis declaration uses 64 bytes of temporary track storage.
- The [geometry tests](../tests/test_grid_minmax.c) cover successive minimums, partial factors, nested percentages, gaps and overflow. When the grid height depends on its rows, a percentage minimum first acts as an automatic minimum and then resolves against the measured height. With content heights of 12px and 4px, `minmax(0%,.5fr) minmax(0,1.5fr)` produces a 30px grid. Changing the first minimum to `0px` produces a 24px grid. A stretched item can shrink below its contents while retaining its own minimum height, borders and padding.
- The [SrvrUI tests](../tests/test_grid_minmax_paint.c) compare pixels at 1× and 2×, logical hit targets for nine links, clipping and a nested highlight. A script resizes the grid from 100px to 120px and back at 100% and 200% zoom.
- The [geometry adapter](../tests/test_wpt_grid_minmax.c) reads the [pinned WPT input](../third_party/wpt/css/css-grid/grid-definition/flex-content-resolution-columns-001.html) and embeds the [original stylesheet](../third_party/wpt/css/support/grid.css). It checks 28 items in 14 text-free grids at both zoom levels using upstream width and height annotations and consecutive positions. Changing the 75px minimum to zero broke four item comparisons. Changing the 0.5fr maximum to 2fr broke eight. Explicit positions agree with automatic placement in these examples. The adapter excludes text and intrinsic font measurements, does not exercise explicit placement or run the upstream harness, and stays outside the pixel baseline.

Four pages using explicit zero minima initially differed from Chrome for Testing by 951,818 pixels. Equivalent controls with bare fractions matched. Additional pages exposed 30,132 differing pixels in measured rows and 515,818 in cyclic percentage minimums. The latter required distinguishing zero lengths from zero percentages during measurement.

After correction, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on 29,859,840 pixels across 48 pages with 4,608 grids. Debug and ASan/UBSan also matched an independent rational model on 20,000 generated axes. The model initially froze a track that exactly met its minimum. Chrome confirmed the engine’s 60px, 30px and 33px result for `.5fr minmax(30px,.25fr) 33px` in 153px. The corrected model uses strict inequality and exact fractions even for zero remaining space.

The macOS matrix passed 1,001 checks across Debug (206), ASan/UBSan (206), atlas Release (203), viewer-disabled Release (171) and desktop XPC (215). All 199 static pairs passed at both densities. Thirteen Debug executables reported zero leaked bytes.

Later work adds [min-content minimums with fixed maximums](#min-content-minimums-with-fixed-maximums) and [flexible maximums](#min-content-minimums-for-flexible-columns). Descendants of measured items still use their initial layout when the final track height changes.

### Explicit grid shorthands

[`grid-template`](https://www.w3.org/TR/css-grid-1/#explicit-grid-shorthand) and [`grid`](https://www.w3.org/TR/css-grid-1/#grid-shorthand) accept the explicit `rows / columns` form. For example, `grid: 20px 1fr / 40px 1fr` defines a 20px first row and a 40px first column. Both axes accept `none` and the supported track lists. A single `none` clears both axes. Both shorthands and the track longhands accept `initial`, `unset` and `inherit`.

The [parser tests](../tests/test_css.c) cover invalid lists on either side, independent `!important` winners, inheritance of repeated minimums and gap preservation. Unsupported line names and named areas invalidate the declaration. The [auto-flow forms](#column-auto-placement) are available on `grid`. The [implicit track properties](#implicit-grid-tracks) reset with `grid` and survive `grid-template`.

Four pinned reftests cover nested and positioned grids and oversized content. Disabling just the shorthand declarations in temporary copies broke all four, producing 1,650,000 differing pixels across the two densities. A separate [geometry adapter](../tests/test_wpt_grid_short.c) embeds the original [grid](../third_party/wpt/css/support/grid.css) and [alignment](../third_party/wpt/css/support/alignment.css) stylesheets into the [distribution test](../third_party/wpt/css/css-grid/grid-definition/flex-content-distribution-001.html). All six annotated item sizes and offsets passed at 100% and 200% zoom. A centered 35px item in a 50px track group starts at 8px and 15px respectively. Changing `0.7fr` to `0.4fr` broke all twelve comparisons.

The initial Chrome comparison found 787,504 differing pixels for each shorthand, 1,064,730 for important shorthand overrides and 168,658 for independent longhand winners. Longhand controls and invalid overrides matched. After implementation, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched all 14,929,920 pixels across 24 pages with 2,304 grids. Debug and ASan/UBSan matched an independent rational model for 20,000 generated axes with valid shorthands, malformed overrides and independent cascade priorities.

### Live class lists

The test host exposes [`element.classList`](https://dom.spec.whatwg.org/#interface-domtokenlist) with live [`value`](#reflecting-the-class-attribute), `length`, `item()`, `contains()`, `add()`, `remove()`, `toggle()` and `replace()`. A saved list sees staged `className` writes and published changes. [Binding tests](../tests/test_script_class_list.c) cover identity, case sensitivity, duplicate tokens, absent versus empty attributes, long tokens, invalid receivers, validation before mutation and multi-element updates. Empty mutation tokens raise `SyntaxError`. Tokens containing ASCII whitespace raise `InvalidCharacterError`, also reported to C as `SB_SCRIPT_INVALID_CHARACTER`.

- The [invalidation adapter](../tests/test_wpt_class_list.c) runs the original class-list statements from [shared arguments](../third_party/wpt/css/selectors/invalidation/has-shared-argument-multiple-rules.html) and [negated matches](../third_party/wpt/css/selectors/invalidation/has-with-not.html). The host supplies the named elements and checks computed colors before and after each flush. Changing the token in each temporary fixture broke the corresponding color check. The upstream harness, `getComputedStyle()` and separate tree insertion cases do not run.
- The [SrvrUI test](../tests/test_grid_short_paint.c) changes grid templates through the class list. It checks pixels, row and column gaps, four link targets, a failed rebuild and a successful change and restore at two zooms and two display densities.

Class mutations share the [32-element batch](../tests/test_script_batch.c) with text changes. [Primitive token conversion](../tests/test_script_class_token_coercion.c) runs before validation and duplicate removal. The resulting strings must be representable by the document. Embedded NULs and unpaired surrogates remain unsupported. Duplicate elimination on writes can take quadratic time within the script step limit. The host reports catchable named errors without a full DOMException implementation. The viewer remains script-free.

A differential run compared 2,500 four-call sequences before and after publication. Debug and ASan/UBSan matched WebKit on all 10,000 calls. Chrome differed on 79 sequences, all involving a zero-argument `add()` with no class attribute. Chrome created an empty attribute. The engine follows the [DOM update steps](https://dom.spec.whatwg.org/#concept-dtl-update) and preserves absence when both the attribute and tokens are absent.

A separate interruption sweep replaced the document or cancelled the call at each of 326 poll points during an add, remove and lookup sequence. Both Debug and ASan/UBSan rejected retired bindings and discarded cancelled writes at every point.

The macOS matrix passed 1,021 checks across Debug (210), ASan/UBSan (210), atlas Release (207), viewer-disabled Release (175) and desktop XPC (219). All 203 static pairs passed at both densities. Thirteen Debug executables reported zero leaked bytes.

### Implicit grid tracks

[`grid-auto-rows`](https://www.w3.org/TR/css-grid-1/#propdef-grid-auto-rows) accepts patterns of up to eight nonnegative lengths, percentages, supported `minmax()` ranges, `fit-content()`, `auto`, `min-content` and `max-content` values. The pattern repeats from the first row after the explicit template. With a 10px explicit row and `grid-auto-rows: 3px 5px`, the first five rows measure 10px, 3px, 5px, 3px and 5px. In row flow, a grid without explicit columns uses the first value from `grid-auto-columns`. Both properties accept standalone `auto`, `inherit`, `initial` and `unset`.

The [parser tests](../tests/test_css.c) cover zero lengths, zero percentages, invalid lists, inheritance and independent shorthand priority. The style stores both track patterns and their lengths. The [layout tests](../tests/test_grid_auto.c) cover more than eight rows, percentage gaps, mixed flexible and fixed tracks, alignment and rollback after overflow. The [SrvrUI test](../tests/test_grid_auto_paint.c) uses live class lists to change the pattern, preserve it through `grid-template`, clear it through `grid` and restore it. It checks full frames, clipped links and gaps at 100% and 200% zoom and both display densities.

If every row has a track definition and the grid height is automatic, percentage rows first contribute their content heights. After measurement, percentages resolve against the resulting grid height. For 10px and 20px items in two 50% rows, Chrome placed the second item at 15px. The previous [explicit-row test](../tests/test_grid_percent.c) expected 10px, the boundary from the measurement pass. The updated assertion and the equivalent implicit-row test now check 15px. A separate comparison found 264,140 differing pixels when a minimum height gave fixed implicit rows extra stretch. Only content-sized implicit rows can share that space.

The [WPT geometry adapter](../tests/test_wpt_grid_auto.c) embeds the [pinned stylesheet](../third_party/wpt/css/support/grid.css) and checks ten items in five grids from [explicit-grid-size-001](../third_party/wpt/css/css-grid/grid-definition/explicit-grid-size-001.html). The first grid has one implicit 10px row and column. Four explicit grids serve as controls. Changing either implicit dimension in a temporary copy broke the first comparison at both zooms. The adapter excludes the six named-area grids and does not execute the upstream JavaScript harness.

[Intrinsic patterns](../tests/test_grid_intrinsic_tracks.c) apply in both directions. For `grid-auto-columns: min-content max-content`, the column just before the explicit grid uses the whole line and the column just after it uses the longest word. In 1,600 comparisons of two text columns with Chrome, differences fell from 1,105 to zero. A further 1,728 layouts with automatic placement, numbered lines, gaps and alignment on both axes went from 1,038 mismatches to zero. The probes use synthetic text advances.

The adapter also checks 27 items in 15 grids from the pinned [placement](../third_party/wpt/css/css-grid/implicit-grids/grid-auto-columns-rows-resolution-001.html) and [auto-flow](../third_party/wpt/css/css-grid/implicit-grids/grid-auto-columns-rows-auto-flow-resolution-001.html) fixtures. It reads the original font shorthand and uses a one-em text advance. The fixed and intrinsic cases went from ten geometry failures at the two zooms combined to zero. This required preserving mixed placement in column flow when measuring implicit rows. The five additional range grids supply nine of the 27 items. All 12 mismatches across the two zooms disappeared after resolving both ends of the ranges and computing the `10em` row minimum from the cascaded font size.

[Repeated ranges](../tests/test_grid_auto.c) use a common growth limit for each pattern slot. Each occurrence receives its own share of the available space. In a 150px grid with ten rows alternating between `minmax(10px,12px)` and `minmax(10px,30px)`, each pair grows to 12px and 18px. Both implicit and explicit tracks resolve `em` and `rem` after the font cascade. A child that inherits the track list keeps its parent's computed lengths. The engine caps each resolved length at 32,767 CSS pixels.

Chrome comparisons of implicit ranges went from 1,728 mismatches to zero for definite sizes. Two overflow cases needed a separate alignment correction. For example, a 20px grid containing two 15px columns and a 5px gap places them at −15px and 5px with [end alignment](../tests/test_grid.c). After the initial range implementation, 344 of 1,152 auto-height cases and 1,260 of 1,728 intrinsic-width cases still differed. Measuring cyclic bounds at each occurrence closed both sets of differences. The [paint checks](../tests/test_grid_auto_paint.c) change a repeated range through a custom property, then verify clipped link targets and restoration.

Each occurrence of an [implicit track](../tests/test_grid_intrinsic_tracks.c) can have its own content limit. The engine resolves fixed bounds once per pattern and measures each item separately. The same `fit-content(20%)` slot can therefore yield 20px for a short phrase and 25px for an unbreakable word in a 100px grid. For `minmax(auto,6px)`, the 6px maximum can cap the automatic content contribution. A specified 28px minimum still takes precedence, as do the item's padding, borders and margins.

The first implementation of intrinsic bounds fixed 1,024 differences across 1,728 block comparisons and 2,553 across 2,800 text comparisons with Chrome. A separate set with content-based floors started with 1,664 differences across 1,728 block comparisons and 2,603 across 2,800 text comparisons. Preserving outer sizes closed the last 90 text differences and all 273 differences in a further 648 explicit and implicit controls. All five sets now match. The text comparisons use fixed metrics. These checks also matched for 1,152 auto-height and 1,728 intrinsic-width controls.

Initial comparisons with Chrome found 929,716 differing pixels for fixed implicit rows, 890,999 for percentage rows, 792,190 for repeating patterns and 383,211 for fixed implicit columns. Equivalent explicit controls matched. After correction, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on 39,813,120 pixels across 64 pages with 6,144 grids. Debug and ASan/UBSan matched a rational model on 15,000 generated axes with implicit tracks and a further 20,000 shorthand cases.

The macOS matrix passed 1,036 checks across Debug (213), ASan/UBSan (213), atlas Release (210), viewer-disabled Release (178) and desktop XPC (222). All 203 static pairs passed at both densities. Thirteen Debug executables reported zero leaked bytes.

Implicit flexible tracks and mixed `auto` lists remain unsupported. Percentage rows mixed with content-sized implicit rows still use their intrinsic heights in an auto-height grid. Resizing measured items does not lay out their descendants a second time.

### Column auto-placement

With [`grid-auto-flow: column`](https://www.w3.org/TR/css-grid-1/#propdef-grid-auto-flow), items fill the explicit rows in CSS order before starting another column. A grid without explicit rows uses a single implicit row. The [`grid` shorthand](https://www.w3.org/TR/css-grid-1/#grid-shorthand) accepts `auto-flow` on either axis. For example, `grid: 10px 10px / auto-flow 15px 20%` creates two rows and alternates column widths between 15px and 20% of the grid width. Both implicit axes accept patterns of up to eight fixed or percentage sizes. The pattern starts immediately after the explicit tracks.

The [layout pass](../src/layout/layout.c) measures each automatic column from the largest outer contribution among its items. With a 100px grid, 2px gaps and contributions of 10px, 20px and 0px, the default stretch distributes the remaining 66px equally. The columns finish at 32px, 42px and 22px wide. A later column can increase the height of an earlier row. The engine records each item's drawing commands in paint order, then moves them into place after measuring all columns.

- [Cascade tests](../tests/test_css.c) check shorthand resets, inheritance, importance and invalid declarations. A fixed zero length is distinct from `0%`, `0fr` and `.0001fr`.
- [Geometry tests](../tests/test_grid_flow.c) cover gaps, ordering, automatic sizes, fractional rows, repeating implicit columns, more than eight columns and rollback after an overflowing reflow. The [SrvrUI test](../tests/test_grid_flow_paint.c) checks the entire frame and link destinations as a script changes the class list and restores row flow at two zooms and display densities.
- The [pinned negative-margin test](../third_party/wpt/css/css-grid/grid-items/grid-items-contribution-negative-margins.html) uses a 100px item with a −100px left margin. It contributes zero to the first column. The next item fills the visible square. Switching to row flow or removing the negative margin in separate temporary copies each changed 50,000 pixels across the two densities. The original input and reference matched their pinned blob IDs.

Four pages with explicit rows and columns initially differed from Chrome for Testing by 720,790 pixels. Transposing the items into row flow gave identical Chrome images and four passing controls. After implementing column flow, 411 pixels still differed on percentage tracks. Chrome measured the third edge of `10% 25% 15%` in an 89px grid at 44.484375px. Resolving each percentage to 1/64px before adding the tracks puts that edge at pixel 44. The previous exact sum of 44.5px rounded to 45.

Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on 31,104,000 pixels across 50 pages containing 4,800 grids. Debug also matched the previous 168 pages of implicit, fractional, minimum and percentage track comparisons. An independent rational model with the same 1/64px percentage resolution agreed with Debug and ASan/UBSan on 15,000 generated axes. The macOS matrix passed 1,046 checks across Debug (215), ASan/UBSan (215), atlas Release (212), viewer-disabled Release (180) and desktop XPC (224). The [offline baseline](#pinned-reftest-baseline) passed all 204 static pairs at both densities. Fifteen Debug executables reported zero leaked bytes.

Automatic column measurement currently covers simple content. Complex intrinsic widths, flexible implicit tracks and lists mixing `auto` with fixed sizes remain open. The parser accepts `dense` where it produces the same result as ordinary placement for single-cell, fully automatic items.

### Numeric grid placement

The [line placement properties](https://www.w3.org/TR/css-grid-1/#line-placement) and [shorthands](https://www.w3.org/TR/css-grid-1/#placement-shorthands) accept nonzero signed line numbers, `auto` and numbered spans. For example, `grid-area: 1 / 2 / 3 / 4` starts at row line 1 and column line 2. It covers two rows and two columns, including their intervening gaps. A definite start and an automatic end select one track. Reversed lines swap, and identical lines use an automatic end.

The [layout pass](../src/layout/layout.c) finds the outermost occupied lines before sizing the grid. Empty intervening tracks still contribute to its size. The engine measures a spanning item against its complete area and paints overlapping items in CSS order. It allocates storage per axis and [clamps oversized placements](https://www.w3.org/TR/css-grid-1/#overlarge-grids) to 10,000 tracks in either direction from the start of each explicit axis.

- [CSS tests](../tests/test_css.c) check shorthand order, omitted values, individual longhand priorities, inheritance and invalid declarations. The [geometry tests](../tests/test_grid_lines.c) cover distributed spacing, percentage descendants, repeated implicit tracks on either axis, the last supported track and reflow rollback.
- [SrvrUI tests](../tests/test_grid_lines_paint.c) stage and publish a class change that moves a link into another link's area, then restore the original grid. Every pixel and link destination agrees with independent expected rectangles at 100% and 200% zoom. Paint also runs at both display densities.
- The [geometry adapter](../tests/test_wpt_grid_lines.c) checks all seven annotated boxes in four [trailing-column grids](../third_party/wpt/css/css-grid/implicit-grids/grid-item-placed-in-trailing-implicit-column-001.html) at both zooms without running the upstream harness. Altering column lines in a temporary copy failed eight comparisons. Altering the repeated sizes failed four.
- The [implicit track list pair](../third_party/wpt/css/css-grid/implicit-grids/grid-support-grid-auto-columns-rows-002.html) initially differed by 12,500 pixels at 640 × 360. Its [reference](../third_party/wpt/css/css-grid/reference/grid-support-grid-auto-columns-rows-002-ref.html) uses absolute positioning. The runner checks the caption ink and all 11,000 pixels of the six colored rectangles. Removing the column or row span in separate copies produced 10,000 or 8,750 different pixels across both densities. All three new WPT files matched the pinned Git blobs.

The first implementation increased the minimum view budget for `<p>x</p>` to 33,140 bytes on arm64, failing the existing [memory check](../tests/test_limits.c). Grouping byte-sized fields in the private style and node records reduced padding. The minimum fell to 32,372 bytes and the original test passed unchanged.

Two pages with explicit one-cell ranges initially differed from Chrome for Testing by 351,129 pixels. The same pages with automatic ends gave identical Chrome images. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on 7,464,960 pixels across 12 pages with 1,152 grids. These included reversed lines, overlapping boxes and equivalent `grid-area` and axis shorthands. Debug and ASan/UBSan also matched an independent calculation of 54,356 item ranges in 12,000 generated grids and reproduced the previous 50 pages of column-flow comparisons.

The macOS matrix passed 1,061 checks across Debug (218), ASan/UBSan (218), atlas Release (215), viewer-disabled Release (183) and desktop XPC (227). All 205 static WPT pairs passed at both densities. Eighteen Debug executables reported zero leaked bytes.

### Negative lines and locked items

[Negative line numbers](https://www.w3.org/TR/css-grid-1/#line-placement) count from the end of the explicit grid. In a three-column template, `grid-column: 1 / -1` covers all three columns even if another item creates additional tracks. The [implicit track pattern](https://www.w3.org/TR/css-grid-1/#auto-tracks) extends backwards from the start and forwards from the end. With `grid-auto-columns: 30px 10px`, the column immediately before the explicit grid is 10px wide. The first column after it is 30px wide.

The [placement algorithm](https://www.w3.org/TR/css-grid-1/#auto-placement-algo) also handles single-cell items assigned to rows when all columns are automatic. It fills each locked row in CSS order, adds enough shared columns for the longest row, then places fully automatic items in the remaining cells. Column flow exchanges the two axes. Each locked line has a contiguous run of occupied cells, so this case uses one counter per line and needs no two-dimensional occupancy matrix.

- [CSS tests](../tests/test_css.c) distinguish `-2` from `span 2` through shorthands, importance and inheritance. The [geometry tests](../tests/test_grid_negative.c) cover mixed signs, gaps, leading and trailing patterns, percentages, flexible tracks, oversized placements and both flow directions. The [SrvrUI test](../tests/test_grid_negative_paint.c) moves a link across the explicit grid boundary and checks paint and hit order before and after a script publishes the change.
- The [WPT adapter](../tests/test_wpt_grid_negative.c) checks all 18 items from [negative line placement](../third_party/wpt/css/css-grid/placement/grid-negative-line-placement-001.html) and all 40 from [row-locked placement](../third_party/wpt/css/css-grid/placement/grid-implicit-columns-for-items-locked-to-row-001.html) at 100% and 200% zoom. Both original files match their pinned Git blobs. Changing negative lines or the backwards pattern in separate temporary copies failed 14 and four comparisons. Changing implicit column widths or locked rows failed 16 and 12. The subsequent intrinsic sizing work adds the two container width checks.

Two pages using negative lines initially differed from Chrome for Testing by 425,340 pixels. Equivalent expanded positive templates matched both renderers. The first locked-item pass handled omitted placement but missed the equivalent `auto / span 1`. Recognizing the single-cell span resolved 358,630 remaining pixel differences across four pages. Debug and ASan/UBSan each matched an independent model of 84,575 item ranges in 12,000 grids and matched Chrome on the previous 12 pages of positive placements.

Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on 4,976,640 pixels from eight pages with 768 grids. The macOS matrix passed 1,076 checks across Debug (221), ASan/UBSan (221), atlas Release (218), viewer-disabled Release (186) and desktop XPC (230). All 205 static WPT pairs passed at both densities. Twenty-one Debug executables reported zero leaked bytes.

Rows still need sizes that the engine can resolve before item layout. General mixed placement, automatic multi-track spans, intrinsic sizing of spanning items, named lines and placing absolutely positioned children by grid line remain open.

### Max-content widths for grids and simple blocks

[CSS Grid §5.2](https://www.w3.org/TR/css-grid-1/#intrinsic-sizes) includes the tracks and gutters in a grid’s intrinsic size. The engine now plans placement once before applying width limits or centering the grid. The same plan supplies both the [max-content width](https://www.w3.org/TR/css-sizing-3/#max-content) and the final item positions. Fixed columns, repeating implicit patterns and simple content-sized implicit columns participate. A cyclic percentage gap contributes zero to intrinsic width and resolves against that width during final layout.

- The [CSS tests](../tests/test_css.c) cover cascade, inheritance and resetting the width keywords. Inherited `ch` widths keep the original font size. The [layout tests](../tests/test_grid_max.c) cover multiword text in narrow parents, leading and trailing columns, empty grids, min/max bounds, padding, borders, auto margins and cyclic gaps.
- The [SrvrUI test](../tests/test_grid_max_paint.c) switches a centered grid between automatic and max-content widths using `classList`. It checks the previous frame while each change is pending, then every pixel and link target after publication and restoration at 100% and 200% zoom, with 1× and 2× paint density.
- The [placement adapter](../tests/test_wpt_grid_negative.c) now includes [implicit track placement](../third_party/wpt/css/css-grid/placement/grid-implicit-track-placement-001.html). Across the three pinned files it checks 77 item rectangles, the two annotated container widths of 180px and 175px, and 15 separately derived container widths at both zoom levels. It reads geometry annotations without executing the upstream scripts. Changing `max-content` to `auto` in temporary copies failed four annotated and 16 derived comparisons. Moving a far placement from line 20 to 19 failed four comparisons.

The fixed-track pages initially differed from Chrome by 282,024 pixels and the pages with an automatic implicit column differed by 404,704. All four calculated-width controls matched. After the fix, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched all 4,976,640 pixels across eight pages with 768 grids. Each build also matched an independent pixel model for 55 grids with mixed patterns and competing min/max bounds.

Debug and ASan/UBSan each matched a separate model of 4,000 grids at 100% and 200% zoom. The model sorts items by CSS order, fills their locked rows, takes the largest outer width in each automatic column and adds the explicit tracks and gaps. A minimal paragraph still fits within the 32 KiB memory test.

The macOS matrix passed 1,086 checks across Debug (223), ASan/UBSan (223), atlas Release (220), viewer-disabled Release (188) and desktop XPC (232). All 205 static WPT pairs passed at both densities. Twenty-three Debug executables reported zero leaked bytes.

### Fixed minimum and maximum grid tracks

Explicit columns and rows accept length and percentage bounds in `minmax()`. The engine [initializes each track](https://www.w3.org/TR/css-grid-1/#algo-init) at its minimum and raises a lower maximum to that minimum. After subtracting gaps and reserving flexible-track bases, it [shares free space equally](https://www.w3.org/TR/css-grid-1/#algo-grow-tracks) until each track reaches its limit or space runs out. For example, `minmax(10px, 20px) minmax(10px, 40px)` in 50px yields 20px and 30px. The first column stops growing at 20px.

A grid in a flex row can use its max-content width as its [flex base size](https://www.w3.org/TR/css-flexbox-1/#algo-main-item). The engine measures the grid before distributing space and uses its minimum contribution for the automatic minimum where applicable. In a 100px row with 10px and 20px grid tracks and a 10px sibling, an empty grid used to yield widths of 91px and 9px. Adding two grid children pushed the sibling onto another line. Both cases now produce adjacent 30px and 10px boxes.

- [CSS tests](../tests/test_css.c) cover repetition, absolute units, shorthand expansion, inheritance and reset. [Geometry tests](../tests/test_grid_fixed.c) cover both axes, flexible minima, overflow and nested flex sizing. The [SrvrUI test](../tests/test_grid_fixed_paint.c) verifies the four linked cells, gutters, uncovered space and row padding in the pixel buffer when a script expands and restores the grid, including the state before each flush.
- The [WPT adapter](../tests/test_wpt_grid_fixed.c) checks three empty horizontal grids at 100% and 200% zoom. [Intrinsic width](../third_party/wpt/css/css-grid/layout-algorithm/grid-intrinsic-width-minmax-tracks-001.html) expects 80×10 and 20×10 with a width cap. [Sizing constraints](../third_party/wpt/css/css-grid/grid-model/grid-container-sizing-constraints-001.html) expects 100×100. The adapter retains the selected markup and inline CSS and supplies the two relevant external declarations for the first file. It skips the harness and other cases. Both files match the pinned blobs. Altering the column limit, width cap, row limit or column size in separate temporary copies failed each comparison at both zoom levels.
- The first implementation reapplied an automatic grid’s `max-height` to the track calculation. A Chrome comparison showed that the rows keep their intrinsic sizes and can overflow. With a 2px gap, a 26px height produces two 12px rows, while a 26px maximum height permits the same tracks to reach 20px and 40px. The regression covers automatic and numbered placement. Percentage gaps still resolve against the final height.

The explicit minmax pages initially differed from Chrome for Testing by 467,242 pixels. Nested flex pages differed by 387,444 pixels. The explicit-width controls matched throughout. An independent numerical model solved for the common increase in track sizes across 3,000 generated configurations with two to six tracks, unequal limits, gaps and overflow.

Debug and ASan/UBSan each passed all 47,436 track geometry comparisons. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on 24 new pages (14,929,920 pixels), eight earlier max-content pages and four focused height and flex comparisons. The macOS matrix passed 1,101 checks across Debug (226), ASan/UBSan (226), atlas Release (223), viewer-disabled Release (191) and desktop XPC (235). All 205 static WPT pairs passed at both densities. Thirty-one Debug executables reported zero leaked bytes.

[Percentage bounds](../tests/test_grid_fixed.c) resolve against the inner grid size before gaps. The [scripted paint check](../tests/test_grid_fixed_paint.c) switches an 80px grid to `minmax(30%,40%) minmax(5%,50%)` on both axes. The first track expands from 20px to 32px and moves the linked cells. The second stays 40px wide. In 2,304 definite-size Chrome comparisons, 2,048 mismatches fell to zero when comparing rounded edges. Comparing each width or height rounded independently still gives 130 one-pixel differences.

When grid height depends on its tracks, a percentage maximum first behaves as auto. The second pass resolves percentage bounds against the measured height. This fixed 272 of 1,152 auto-height cases with no remaining mismatches. During intrinsic width measurement, percentage columns and percentage bounds in explicit ranges also use the item's contributions. The final layout resolves percentages against that width. All 1,728 min-content and max-content range comparisons matched Chrome after this change, up from 468. A further 384 bare percentage controls went from no matches to all matching.

[Percentage maxima with intrinsic minimums](../tests/test_grid_intrinsic_tracks.c) can produce different widths for the same content. In a 40px grid, a 25% maximum caps an automatic minimum at 10px. The longest word forces a 15px minimum with `min-content` and the full line requires 30px with `max-content`. Switching the minimum through a custom property exercises all three at two zooms. Across 1,632 row and column comparisons with Chrome, differences fell from 1,506 to zero. All 864 fixed-metric text comparisons also matched.

Flexible implicit ranges, intrinsic contributions from spanning items and general mixed placement remain open.

### Minimum intrinsic width and automatic placement

A grid with two `minmax(30px, 40px)` columns and no gap measures 60px at [min-content width](https://www.w3.org/TR/css-sizing-3/#min-content) and 80px at max-content width. Both sizes respect width constraints and auto margins. The [geometry tests](../tests/test_grid_min.c) also cover simple text, implicit columns and flex items. The text test originally returned a constant glyph advance at both zooms. Scaling that measurement with the requested font size lets the same 20px word measure 40px at 200%.

The [placement algorithm](https://www.w3.org/TR/css-grid-1/#auto-placement-algo) handles a fixed column with an automatic row alongside fully automatic items in row flow. Column flow exchanges the axes. For example, in a three-column grid, placing a unit item in column three sends the next automatic item to a new row. With `grid-auto-flow: dense`, the second item fills the first column of the first row. The engine keeps a cursor for sparse placement and one count per slot for dense placement. This works when every item on the advancing axis is automatic and every item occupies one cell. Arbitrary combinations of locked rows, locked columns and spans still require more general placement.

- The [WPT geometry adapter](../tests/test_wpt_grid_fixed.c) now covers six original horizontal grids at 100% and 200% zoom. The three added cases measure 60×10, 70×10 with a width floor, and 100×100 in a float. Altering each minimum in temporary fixtures broke both zoom comparisons. The adapter checks the selected boxes, without running the upstream harness.
- Initial comparisons found 1,822,004 differing pixels on ten min-content pages and 126,160 on ten calculated-width controls. The control failures occurred only with implicit columns. Explicitly selecting the first row fixed those controls without changing Chrome’s output. This isolated the placement issue from the width keyword. Debug and ASan/UBSan subsequently matched an independent occupancy model for 12,800 items across 1,600 seeded layouts in CSS order.

### Toggling classes and repainting

The script host implements [`classList.toggle(token, force)`](https://dom.spec.whatwg.org/#dom-domtokenlist-toggle) for string tokens. The return value reports membership after the call. Forced no-ops preserve the original spacing and duplicate tokens, and leave a missing attribute absent. A real change still uses the staged publication path. The [binding tests](../tests/test_script_class_list.c) exercise validation, receiver checks, optional force, pending writes and persistence. Debug, ASan/UBSan and Chrome each matched an independent model for 2,000 six-call sequences. The engine also preserved each result after publication.

- The [toggle adapter](../tests/test_wpt_toggle.c) uses 14 selected string-token calls from the pinned [DOM class list fixture](../third_party/wpt/dom/nodes/Element-classlist.html). Eight calls switch membership and six use the forced operations behind the upstream add and remove helpers. Local helpers check return values, serialization and persistence after flush. This excludes token coercion, mutation observers and the full upstream harness.
- The [invalidation test](../tests/test_wpt_class_list.c) adds local toggle scripts to an existing `:has()` fixture and checks both color transitions and restoration. The [SrvrUI test](../tests/test_grid_min_paint.c) changes a centered grid from 32px to 52px and back. It checks the pre-flush frame, every published pixel and link targets at 100% and 200% zoom with 1× and 2× paint density.

Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome for Testing on 28 new pages (17,418,240 pixels), eight explicit-row controls and 32 earlier grid pages. The new pages include 960 grids with sparse and dense placement, signed lines, both flow directions and CSS ordering. The macOS matrix passed 1,116 checks across Debug (229), ASan/UBSan (229), atlas Release (226), viewer-disabled Release (194) and desktop XPC (238). All 205 static WPT pairs passed at both densities. Thirty-seven Debug executables reported zero leaked bytes.

### Wrapping text in implicit grid columns

A child containing `XXXXX XXXXXX` measures 120px on one line with the test font and needs at least 60px for its longest word. In a max-content grid capped at 100px, a percentage-sized child used to collapse the grid to zero. An auto-sized child kept a 120px track that overflowed the grid. Both now wrap into a 100×20px box. At min-content width, both measure 60×20px.

- [CSS Sizing §5.2.1](https://www.w3.org/TR/css-sizing-3/#percentage-sizing) governs cyclic percentages. When a child’s width depends on the track being measured, the engine measures its contribution with an automatic width and no percentage maximum. It resolves the percentage against the finished track during layout. A 50% child in a 120px track therefore measures 60px.
- The layout pass saves minimum and preferred widths per implicit auto column. [Grid §11.6](https://www.w3.org/TR/css-grid-1/#algo-grow-tracks) distributes room equally up to the individual limits after gaps and flexible bases. The [geometry tests](../tests/test_grid_text.c) cover unequal limits, start and stretch alignment, no-wrap text, percentage children and clamps at two zoom levels.
- The [geometry adapter](../tests/test_wpt_grid_text.c) reads eight grids and their children from the pinned [grid width constraints fixture](../third_party/wpt/css/css-grid/grid-model/grid-min-max-width-001.html). It retains both 10px and 1000px wrapper sizes and checks 32 boxes across 100% and 200% zoom. It supplies selected support rules and uses a scalable one-em advance for the ASCII fixture in place of Ahem. It does not run the upstream harness. Tightening the maximum to 90px in a temporary copy failed eight comparisons.
- Debug and ASan/UBSan each matched an independent model for 1,500 generated text grids and 47,436 track geometries across 3,000 fixed minmax grids. In a separate monospace comparison, Chrome and SrvrUI each gave the same widths for auto and 100% children. Their glyph metrics differ. For example, the unclamped max-content sample painted 108px in Chrome and 77px with the atlas. All 12 explicit-width controls matched.

The measurements cover simple text in single-column items. Spanning contributions and general nested content remain open. The style representation still combines zero percent and zero pixels for widths, so a cyclic `0%` width can lose its intrinsic contribution.

### Replacing class tokens and repainting

The script host supports [`classList.replace(oldToken, newToken)`](https://dom.spec.whatwg.org/#dom-domtokenlist-replace) for strings. If the old token is missing, the call returns false and preserves the raw attribute. A successful replacement returns true, normalizes whitespace and duplicates, and keeps the earlier position if both tokens were present. The [binding tests](../tests/test_script_class_list.c) check validation order, receiver errors, saved lists and publication. The host publishes all staged token changes together. The viewer remains script-free.

- The [replace adapter](../tests/test_wpt_replace.c) runs ten original string-token calls from the pinned [DOM class list fixture](../third_party/wpt/dom/nodes/Element-classlist.html) with a local helper. It checks the return value, class string and persistence after flush. Coercion, mutation observers and the upstream harness are outside the adapter.
- The [SrvrUI test](../tests/test_grid_text_paint.c) swaps the class on a linked grid to cap its width at 80px and then restores it. It checks line counts, every pixel and link hits before and after each flush at both zoom levels and both paint densities.
- Chrome for Testing, Debug and ASan/UBSan matched an independent model for 2,000 seeded sequences of six replacements. The model checks the boolean result, exact serialization and attribute presence at each step. The engine also preserved the final state after publication.

Debug, ASan/UBSan, atlas Release and viewer-disabled Release each reproduced all 42,301,440 pixels in 68 earlier Chrome grid frames. All 205 static WPT pairs passed at both densities. Forty-one Debug executables reported zero leaked bytes.

The macOS matrix passed 1,136 checks across Debug (233), ASan/UBSan (233), atlas Release (230), viewer-disabled Release (198) and desktop XPC (242).

### Explicit auto columns

In a 140px grid with a 10px gap and 20px and 40px children, the parser used to discard `grid-template-columns: auto auto` and stack both children at x=0. The second child now starts at x=30px with start alignment and x=65px with stretch, matching Chrome. The [parser tests](../tests/test_css.c) cover `repeat()`, `grid-template`, `grid`, inheritance, cascade and atomic rejection of invalid lists. An automatic column is distinct from a zero-length, zero-percent or zero-flex track.

Each [auto track](https://www.w3.org/TR/css-grid-1/#track-sizing) takes contributions from its own single-column items. Row and column flow use the same placement order during measurement and layout. The engine first grows tracks within their limits, allocates flexible space and then [shares remaining stretch space](https://www.w3.org/TR/css-grid-1/#algo-stretch) among explicit and implicit auto columns. Fixed implicit patterns keep their specified sizes.

- The [geometry tests](../tests/test_grid_explicit.c) cover multiple rows, automatic flow in both directions, a leading implicit column, mixed fixed and flexible tracks, text minima and shared stretch. The [SrvrUI test](../tests/test_grid_explicit_paint.c) replaces a class to switch between automatic columns and a fixed template, then restores it. It checks the old frame before flush, full published pixels and row padding at two zooms and display densities, and link hits at both zooms.
- The [WPT adapter](../tests/test_wpt_grid_explicit.c) checks four non-spanning parent annotations in the [intrinsic track fixture](../third_party/wpt/css/css-grid/layout-algorithm/grid-intrinsic-width-minmax-tracks-001.html). The expected widths are 40px and 160px for minimum and maximum content, 70px with a minimum and 20px with a maximum. They all have a 10px row. Two spanning cases reuse the same class names, so the adapter checks the original annotations and both child classes. It supplies equivalent font-size and line-height longhands for the unsupported font shorthand and uses deterministic one-em ASCII advances. Altering the minimum, maximum, gap and row height in separate temporary copies produced two, two, four and eight failures respectively across the two zooms.
- In 2,000 seeded layouts at 100% and 200% zoom, an independent model initially found 31,570 incorrect item rectangles. Debug and ASan/UBSan now agree on every tested x position and width. Both builds also matched separate calculations on 1,500 text grids with explicit auto tracks, 1,500 with implicit auto tracks and 3,000 fixed minmax grids.

See [explicit auto rows](#explicit-auto-rows) for row measurements. Intrinsic contributions from spanning items and general `minmax(auto, …)` sizing remain open.

### Reading the live class count

[`classList.length`](https://dom.spec.whatwg.org/#dom-domtokenlist-length) counts distinct case-sensitive tokens separated by ASCII whitespace. Reading it preserves the attribute’s presence and exact spacing. The [host](../src/dom/document.c) shares token scanning and deduplication with mutation methods. The [binding tests](../tests/test_script_class_list.c) check retained lists, pending and published class changes, reading a second element while a write is pending and a step limit during a read.

The [length adapter](../tests/test_wpt_class_length.c) checks 13 original calls from the [DOM fixture](../third_party/wpt/dom/nodes/Element-classlist.html), including missing attributes, duplicates and all five ASCII whitespace characters. It uses a local helper and verifies persistence after publication. It does not execute the upstream harness. Chrome for Testing, Debug and ASan/UBSan matched a separate model on 2,000 sequences of six class edits. Each sequence checked length, raw serialization and attribute presence before every edit and at the end. The script host also checked the published state.

### Verifying auto columns and renderer cleanup

Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome for Testing on two 90-grid pages with integral controls and on 68 earlier grid frames. The first page originally differed by 57,552 pixels. The second includes explicit and implicit auto columns in the same grid, fixed minmax tracks and empty implicit columns. All 205 static WPT pairs passed at both densities. Forty-five Debug executables reported zero leaked bytes.

The first sanitizer run stopped at a child-process assertion after the [renderer test](../tests/test_renderer.c) deliberately tried to execute a directory. Four isolated reruns and the complete sanitizer rerun passed. A separate comparison repeated the same failure 250 times each with the renderer and direct `posix_spawn`, under Debug and sanitizers. In 998 of 1,000 calls an immediate nonblocking wait returned zero. All 998 reported no children at the first 1ms follow-up. No wait returned a PID. This is consistent with [Darwin’s internal cleanup after a failed spawn](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/kern/kern_exec.c). The test now requires no children before the failed spawn and retries only a zero result for up to 50 one-millisecond intervals. Any returned PID, unexpected error or persistent child still fails. The final check remains immediate. The revised test passed in all five configurations, including three consecutive sanitizer runs. Renderer code is unchanged.

The macOS matrix passed 1,156 checks across Debug (237), ASan/UBSan (237), atlas Release (234), viewer-disabled Release (202) and desktop XPC (246).

### Fractional fixed grid tracks

The parser used to round 47.5px and 24.5px to 48px and 25px. The grid now preserves both fractions through zoom and rounds the accumulated edges. At 100% the shared boundary lands at 48px and the final edge at 72px. At 200% they land at 95px and 144px. This also corrects whole-pixel tracks at fractional zoom.

- [CSS tests](../tests/test_css.c) cover absolute units, zero, negative and out-of-range values, repeated tracks, fixed `minmax()` bounds, implicit patterns, shorthand and inheritance. The existing signed track field now includes fractional lengths in units of 1/64000 CSS px. Conversion truncates at that precision. Extremely small lengths can disappear, and values near a rounding threshold can lose a 1/64px unit.
- The [layout engine](../src/layout/layout.c) applies zoom before truncating to 1/64px. A Chrome CSS zoom probe measured eight repeated track lengths at four zooms. This order matched all 32 samples. Quantizing before zoom matched 24. The probe uses CSS zoom at device pixel ratio one. The engine’s own zoom is exercised separately in [geometry tests](../tests/test_grid_fraction.c).
- Grids with a complete set of fixed rows reuse the calculated edges even when the container’s height is automatic. At 150% zoom, three 3px rows with 1px gaps used to start at 0, 7 and 13px. Chrome measured 0, 6 and 12px with a 16.5px total height. The engine now places the rows at those offsets and paints a 17px grid. The first pass on 2,400 seeded grids found 4,791 incorrect track rectangles, all in automatic-height grids. Debug and ASan/UBSan each passed all 83,307 comparisons after the gap correction, across seven zooms from 50% to 300%.
- The [SrvrUI test](../tests/test_grid_fraction_paint.c) changes the template from 47.5px and 24.5px to 47px and 25px, then restores it. It checks pending frames, every published pixel, untouched stride padding and both link targets at three zooms. Painting uses 1× and 2× densities.
- A [reference declaration adapter](../tests/test_wpt_grid_fraction.c) extracts track declarations and gap values from pinned [column](../third_party/wpt/css/css-grid/grid-definition/grid-template-columns-fit-content-001-ref.html) and [row](../third_party/wpt/css/css-grid/grid-definition/grid-template-rows-fit-content-001-ref.html) references. It checks equal 47.5px tracks and an unequal 12.5px and 82.5px pair at 100% and 200%. The adapter supplies two empty cells and derives their geometry. It does not run the paired fit-content reftests or exercise their spanning items. Changing the gap from 5px to 7px in each temporary reference independently broke the second cell check.

### Reading class tokens by index

The [DOM host](../src/dom/document.c) implements [`classList.item(index)`](https://dom.spec.whatwg.org/#dom-domtokenlist-item). A saved list reflects pending and published edits. Returned strings keep their original value. An out-of-range index returns `null`, and omitting the index raises a type error. The host applies [unsigned long conversion](https://webidl.spec.whatwg.org/#es-unsigned-long) to supported primitive arguments. Canonical array indices now work through [indexed reads](#spanning-grid-card-and-live-class-lists). Object and function conversion remain open.

The [binding tests](../tests/test_script_class_list.c) cover signed and fractional indices, wrapping at 2³², Unicode, receiver errors and step limits. The tests now use [decimal literals](#decimal-script-literals) directly for fractional arguments. The [WPT adapter](../tests/test_wpt_class_item.c) uses six inputs from the [class list fixture](../third_party/wpt/dom/nodes/Element-classlist.html) and checks 33 method results and 21 indexed results before and after publication. Negative and 0xffffffff bracket keys and the upstream harness remain outside this adapter.

Chrome for Testing, Debug and ASan/UBSan each matched an independent model on 2,000 sequences of four edits. The model checks 21 index forms after mutation, tracks a saved result through every change and checks the published state in the engine.

The macOS matrix passed 1,176 checks across Debug (241), ASan/UBSan (241), atlas Release (238), viewer-disabled Release (206) and desktop XPC (250). All 205 static WPT pairs passed at both densities. Forty-nine Debug executables reported zero leaked bytes. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on the 90-grid fractional page and its positioned control. The 1,824 original pixel differences and the 72 differences in the earlier fixed-width controls are gone. Each build also matched all 68 earlier grid frames.

### Explicit auto rows

The [CSS parser](../src/css/css.c) accepts `auto` in explicit rows, including integer repeats and the `grid-template` and `grid` shorthands. For example, `auto 12px auto` sizes the first and last rows from their contents and preserves the middle row. [Layout](../src/layout/layout.c) measures non-spanning items after resolving the columns, includes vertical margins in their [intrinsic contributions](https://www.w3.org/TR/css-grid-1/#algo-content) and shares remaining [stretch space](https://www.w3.org/TR/css-grid-1/#algo-stretch) among auto tracks. Percentage heights on the items resolve against their final areas before alignment. A grid with `width:fit-content` clamps available space to the supported intrinsic column widths.

- [Geometry checks](../tests/test_grid_rows.c) exercise row and column flow, alignment, definite and minimum heights, percentage children, fixed implicit rows, text wrapping and the fit-content clamp. Each item should paint once. An early integration pass fell through to block layout and painted the children twice.
- A [SrvrUI test](../tests/test_grid_rows_paint.c) changes two auto rows to fixed heights and back using `classList.replace`. It checks publication, pixels, row padding in the buffer and link hits at two zooms, with paint at both densities.
- The [WPT adapter](../tests/test_wpt_grid_rows.c) uses three original [wrapped text cases](../third_party/wpt/css/css-grid/layout-algorithm/grid-auto-rows-content-resolution-001.html) and the first [margin case](../third_party/wpt/css/css-grid/layout-algorithm/grid-item-margin-auto-columns-rows-001.html). It checks the annotated 50×30, 50×30 and 50×60 children and the 40×120 grid at 100% and 200%. It supplies selected support styles and deterministic Ahem-like metrics. The full harness and other cases are outside this check. Changing the column to 60px or the top margin to 25px in temporary copies independently broke the checks.

Chrome matched an independent row model for 1,800 grids at two zooms. The initial engine missed 2,320 of those 3,600 grid and zoom combinations. Debug and ASan/UBSan now pass all 7,200 row comparisons. Separately, the first 90-grid page differed from Chrome in 79,376 pixels across 66 grids. A second page exposed 20,160 differences across 41 grids after initial implementation because 50% children stretched to full height.

Spanning items still do not contribute to auto track sizes. Resizing the item after measurement does not reflow nested percentage descendants. General intrinsic track keywords and `minmax(auto, …)` remain open.

### Decimal script literals

The [lexer](../src/script/lexer.c) accepts [decimal fractions and exponents](https://tc39.es/ecma262/#sec-literals-numeric-literals), including `.5`, `1.`, `1.2e-3` and `1_2.5_0e+1`. It normalizes the significand and exponent in bounded storage and passes digits and an exponent to `strtod`, avoiding a locale-specific decimal separator. It retains 800 significant digits and records whether any later digit was nonzero. Plain integer literals still have the engine's 2⁵³ − 1 limit. BigInt and legacy leading-zero forms remain unsupported. Formatting fractional numbers as strings remains a separate limitation.

The [script tests](../tests/test_script.c) cover malformed tokens, long mantissas, midpoint rounding, overflow, underflow, cancellation and resource limits. The [Test262 adapter](../tests/test_script_decimal262.c) evaluates 20 original conditions from the [leading-dot](../third_party/test262/test/language/literals/numeric/S7.8.3_A2.1_T1.js) and [trailing-dot](../third_party/test262/test/language/literals/numeric/S7.8.3_A3.1_T1.js) fixtures. It skips the throw harness. Debug and ASan/UBSan matched Node 24.18.0 bit for bit on 2,515 valid literals, including subnormals and long mantissas.

The macOS matrix passed 1,196 checks across Debug (245), ASan/UBSan (245), atlas Release (242), viewer-disabled Release (210) and desktop XPC (254). The script-only Release build passed all 11 checks. After percentage-height resolution, Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on both 90-grid pages, their positioned controls and 76 earlier frames. All 205 static WPT pairs passed at both densities. The geometry adapters and Test262 expressions are counted separately. Fifty-five Debug executables reported zero leaked bytes.

### Flexible rows alongside auto rows

For an auto-height `auto 1fr 2fr` grid with content heights 8, 12 and 16px, the rows now measure 8, 12 and 24px. Previously the last row stopped at 16px. [Layout](../src/layout/layout.c) applies the same [indefinite flex fraction](https://www.w3.org/TR/css-grid-1/#algo-flex-tracks) calculation to templates with or without auto rows. It measures non-spanning items at their resolved column widths, retains numbered placement for the measured rows and respects explicit minimums when sharing space. The [parser](../src/css/css.c) accepts `minmax(min-content, <flex>)` for rows, including repeats and shorthands. See [fixed maximums](#min-content-minimums-with-fixed-maximums) for the later extension. Spanning contributions remain open.

- [Geometry tests](../tests/test_grid_row_flex.c) check equal and unequal factors, repeats, min-content minimums and reverse numbered placement at 100% and 200%. The [SrvrUI test](../tests/test_grid_row_flex_paint.c) switches between mixed and fixed rows through `classList.value` and back. It verifies pending and published frames, all three link regions, pixels at both densities and untouched stride padding.
- The [WPT adapter](../tests/test_wpt_grid_row_flex.c) checks 34 annotated children across eleven [row grids](../third_party/wpt/css/css-grid/grid-definition/flex-content-resolution-rows-002.html) at both zooms. It uses selected support styles and deterministic Ahem-like metrics. Changing the first flexible factor from 1fr to 2fr in a temporary copy caused ten mismatches. Separate local probes passed eight further child annotations from the half-factor and zero-minimum cases. The adapter does not run the full file or its harness.
- An independent model matched Chrome for 10,800 row geometries across 1,800 grids at two zooms. Debug and ASan/UBSan now match all of them, closing 1,700 differences in auto-height grids.

### Reflecting the class attribute

[Computed keys on saved class lists](../tests/test_script_class_list_computed.c) support reading `length` and reading or setting `value`. Assigning to an index or the length is rejected. [DOM queries](../tests/test_script_query_coercion.c) convert supported primitives, so `getElementById(42)` can find an ID written as `"42"`. Numeric selectors still have to parse as CSS. Fractional number formatting, object coercion and selectors with NULs or unpaired surrogates remain limited.

The [DOM binding](../src/dom/document.c) reads and writes [`classList.value`](https://dom.spec.whatwg.org/#dom-domtokenlist-value) on a saved list. An absent class reads as the empty string without creating the attribute. Assigning `" foo foo bar "` preserves that exact string and exposes two distinct tokens. A later token edit serializes the ordered set. [Tests](../tests/test_script_class_list.c) check live and retained values, selector matching and rollback of the pending batch after an invalid string or failed call. After [primitive conversion](../tests/test_script_class_coercion.c), the string must contain no NUL or unpaired surrogate.

The [WPT adapter](../tests/test_wpt_class_value.c) checks four expectations from [DOMTokenList-value](../third_party/wpt/dom/lists/DOMTokenList-value.html). An existing span without a class substitutes for a newly created one. The adapter omits the String conversion, class-string checks and upstream harness. It also applies local value assignments to [a selector invalidation fixture](../third_party/wpt/css/selectors/invalidation/has-with-not.html) and checks the ancestor's color before and after publication. Removing duplicates and whitespace from the source span in a temporary copy failed the raw-value check.

Chrome, Debug and ASan/UBSan matched a model for 500 sequences including absent attributes, Unicode, whitespace, duplicate tokens, token edits and selector matches. The engine replay also checked the published state.

The macOS matrix passed 1,216 checks across Debug (249), ASan/UBSan (249), atlas Release (246), viewer-disabled Release (214) and desktop XPC (258). All 205 static WPT pairs passed at both densities. Fifty-nine Debug executables reported zero leaked bytes. Debug, ASan/UBSan, atlas Release and viewer-disabled Release matched Chrome on both new 90-grid pages, their positioned controls and 80 earlier frames. The first page previously differed in 86,040 pixels across 60 grids. The second checks reverse numbered placement with minimums and height constraints.

### Min-content minimums for flexible columns

The [parser](../src/css/css.c) now accepts `minmax(min-content, <flex>)` on both axes. For a grid with a definite available width, [layout](../src/layout/layout.c) measures the largest [min-content contribution](https://www.w3.org/TR/css-grid-1/#algo-single-span-items) from non-spanning items in each such column. That width sets a floor for flexible allocation. Only the auto columns in this combination grow toward their preferred width before the flexible tracks share remaining space. In a narrow container the minimums can force the tracks to overflow.

- [Geometry tests](../tests/test_grid_col_flex.c) check forward and reverse placement, a half factor, a zero-minimum control and two text items. In a 100px grid with `minmax(min-content, 1fr) auto`, the auto track grows from 20px to 50px. The flexible track gets the remaining 50px. At 200% zoom each measures 100px.
- The [WPT adapter](../tests/test_wpt_grid_col_flex.c) checks 22 annotated children in eight [flexible column grids](../third_party/wpt/css/css-grid/grid-definition/flex-content-resolution-columns-002.html) at both zooms. Three mixed cases use 220px, 380px and 400px wrappers. The first produces 260px of tracks. Replacing the min-content minimum with 0px in a temporary copy caused 12 mismatches. The adapter retains the original grid subtrees and styles, uses selected support rules and approximates Ahem with deterministic metrics. The nested fixed-width `inline-block` contributes its outer width to the grid track. These checks cover the annotated child geometry only.
- The [SrvrUI test](../tests/test_grid_col_flex_paint.c) assigns a class string to switch between flexible and fixed columns and back. A saved class list reports each staged value. The test checks publication, every pixel at two densities, untouched stride padding and all four link targets at two zooms.

This subset does not distribute contributions from spanning children or resolve intrinsic container widths for flexible columns. The minimum uses the same bounded text and simple block measurements as auto columns.

### Assigning and reading a class list as a string

The [DOM host](../src/dom/document.c) forwards a string assigned to [`element.classList`](https://dom.spec.whatwg.org/#dom-element-classlist) to the live list's value. The list keeps its identity. Calling [`list.toString()`](https://dom.spec.whatwg.org/#interface-domtokenlist) reads the raw class attribute, including whitespace and duplicate tokens. The [binding tests](../tests/test_script_class_list.c) exercise detached receivers, saved strings, token changes, staged selector matches and rollback after a failed multi-element update. The binding also [converts supported primitive assignments](../tests/test_script_class_coercion.c) to strings. General object coercion and implicit `String(list)` remain unsupported.

The [WPT adapter](../tests/test_wpt_class_string.c) uses the direct method expectation from the [stringifier fixture](../third_party/wpt/dom/lists/DOMTokenList-stringifier.html), three string cases and the assignment from [Element-classlist](../third_party/wpt/dom/nodes/Element-classlist.html). It supplies a span without a class and skips element creation, implicit conversion and the upstream harness. A separate check changes the ancestor color in a [selector fixture](../third_party/wpt/css/selectors/invalidation/has-with-not.html) with adapter-authored assignments. Removing whitespace and duplicates from the source span in a temporary copy failed the string check.

Chrome matched the independent model on 10,800 column geometries from 1,800 seeded grids at two zooms. Before implementation Debug differed on 9,864 checks. Debug and ASan/UBSan now match all of them. Both builds also matched the 500 Chrome-checked class list sequences before and after publication. The column matrices used 90 grids each for flexible widths, minimums that constrain growth and leading implicit tracks. Debug, ASan/UBSan, atlas Release and viewer-disabled Release matched those three Chrome frames, their positioned controls and 84 earlier frames. The first two pages previously differed by 94,320 and 24,264 pixels, respectively.

The macOS matrix passed 1,236 checks across Debug (253), ASan/UBSan (253), atlas Release (250), viewer-disabled Release (218) and desktop XPC (262). The 205 static WPT pairs passed at both densities. Sixty-three Debug executables reported zero leaked bytes.

### Min-content minimums with fixed maximums

Both axes accept [`minmax(min-content, <length>)`](https://www.w3.org/TR/css-grid-1/#funcdef-grid-template-columns-minmax) for supported absolute lengths. The [layout pass](../src/layout/layout.c) measures the minimum before distributing remaining space among tracks that can grow. A larger minimum takes precedence over the maximum. For a 54px grid with `minmax(min-content,30px) minmax(0px,60px)` and contributions of 30px and 16px, the two tracks now occupy 30px and 24px. The previous fallback left 8px unused.

- The [geometry regression](../tests/test_grid_minmax.c) exercises minimums larger than both maximums, a gap and adjacent flexible tracks. The [SrvrUI regression](../tests/test_grid_cap_paint.c) switches the 54px grid to fixed widths and back through a script. It checks the two link regions, pending and published frames, every pixel and stride padding at two zooms and both densities.
- The [WPT adapter](../tests/test_wpt_grid_cap.c) checks 18 annotated children in three [column](../third_party/wpt/css/css-grid/grid-definition/flex-content-resolution-columns-002.html) and six [row](../third_party/wpt/css/css-grid/grid-definition/flex-content-resolution-rows-002.html) grids. It also checks 16 [intrinsic grid widths](../third_party/wpt/css/css-grid/layout-algorithm/grid-intrinsic-width-minmax-tracks-001.html) including margins and minimum and maximum width clamps. These are geometry comparisons at 100% and 200%, using selected support rules and deterministic Ahem-like measurements. Changing the maximum in each temporary fixture produced four column, eight row and two intrinsic-width mismatches.
- The original 90-grid page differed from Chrome by 21,192 pixels across 60 grids. A separate model for 1,800 grids at two zooms agreed with Chrome on all 7,200 track checks. Debug missed 5,796 checks before the change.

Remaining limits include spanning items in intrinsic track sizing, general `minmax(auto, …)`, intrinsic widths of grids containing flexible columns and descendant reflow after measured heights change. The WPT adapters exercise selected expectations without the full upstream harness.

The final macOS matrix passed 1,246 checks across Debug (255), ASan/UBSan (255), atlas Release (252), viewer-disabled Release (220) and desktop XPC (264). Debug and ASan/UBSan both passed the 7,200 track checks. All 205 static WPT pairs matched at both densities. Debug, ASan/UBSan, atlas Release and viewer-disabled Release each matched Chrome on 92 grid frames, including the corrected fixed-maximum page and its positioned control. Sixty-five Debug executables reported zero leaked bytes. These are macOS results. The other target platforms and the deferred manual Mac accessibility and physical input-method checks remain unverified.

### Spanning grid card and live class lists

The [joint regression](../tests/test_card_reflow.c) joins the layout, style, script and SrvrUI paths on the [parallel session fixture](parallel-session.md#first-outcome). A 40px item, a 60px item and an 8px gap previously left a 108px background behind a 168px bar. The grid now grows to 168px. Changing the class to include `card:wide` expands both regions to 208px. Removing the class restores both to 168px.

- The [track sizing tests](../tests/test_grid_span_contribution.c) cover [spanning contributions](https://www.w3.org/TR/css-grid-1/#algo-spanning-items) in a two-column auto grid with numbered placement and a non-percentage gap. They exercise reversed source order, odd widths, empty columns, mixed text, fixed-track controls and a ten-column implicit flow. See [wider grids](#wider-grids-and-positioned-descendants) for the follow-up. Mixed track types within a span, percentage gaps and automatic spanning placement need separate work.
- [Escaped identifiers](../tests/test_selector_escape.c) work in stylesheets and supported selector queries. The shared parser recognizes escaped punctuation and [hexadecimal escapes](https://www.w3.org/TR/css-syntax-3/#consume-an-escaped-code-point), including supplementary characters. This covers class, ID, type and supported pseudo-class names, plus attribute names and values. XHTML type names are case-sensitive. An escape at end of input produces U+FFFD. [Declaration tests](../tests/test_property_escape.c) cover escaped ordinary property names in inline styles and stylesheets.
- A saved [DOM token list](../tests/test_class_list_index.c) supports canonical numeric and string index reads, including staged edits. Missing indices return `undefined` and `item()` returns `null`. Other host properties and indexed writes remain restricted. The ordinary viewer ignores page scripts. The trusted test host supplies the script separately.
- The [nested button test](../tests/test_html_button_scope.c) checks [HTML button start-tag recovery](https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inbody) through a span and across an object scope boundary. It verifies the resulting parentage, text order and following siblings.

The joint test checks every pixel, stride padding and link hit regions during expansion and restoration at 100% and 200% zoom with 1× and 2× backing. Each pending frame stays unchanged until the host flushes. The static initial and widened versions at 320 × 64 CSS pixels differed from Chrome for Testing 159 on 16,000 of 204,800 pixels across both densities before these changes. After the fixes all four frames matched. This comparison covers the two text-free states. The scripted path is checked separately against the expected pixel regions.

### Wider grids and positioned descendants

The [spanning track pass](../src/layout/layout.c) groups explicitly placed items by their start and span. Spans can include automatic and fixed whole-pixel tracks. Fixed sizes and gaps count toward the available width. Only automatic tracks grow. The pass works within the eight-track limit on each axis. It applies the largest planned increase to each affected track before moving on to the next span length. This keeps two overlapping items independent of their source order. The [regression](../tests/test_grid_span_contribution.c) checks both orders. With three 20px base widths and two 4px gaps, 84px and 104px spans produce tracks of 40px, 50px and 50px. A 178px item spanning all three then grows them to 50px, 60px and 60px.

The local comparison against Chrome for Testing 159 used 240 grids each with two, three and four columns. The two-column pass matched all 240 in its group. The three- and four-column groups each had 158 mismatches. All 720 cases matched after the extension. This comparison checks integer offsets and widths under minimum and maximum intrinsic sizing. Fractional geometry needs separate verification.

The [inline sizing tests](../tests/test_inline_intrinsic.c) cover ASCII words split across plain spans, nested spans, collapsed whitespace and fit-content clamps. A deterministic 5px advance gives a 15px minimum and a 45px maximum for `aa <span>bbb</span> cc`. The previous minimum filled the 320px viewport. The measurement path requires consistent font size and wrapping rules and excludes horizontal decorations and positioned spans.

The [positioning tests](../tests/test_absolute_ancestor.c) check an absolutely positioned link under a static wrapper in a positioned block. Its origin moved from (73, 24) to (44, 26), matching Chrome. The [containing block](https://www.w3.org/TR/css-position-3/#def-cb) supplies the padding box and final height. Tests check both percentage and fixed dimensions, static positions, paint order, link hits and the [overflow exception](https://www.w3.org/TR/CSS22/visufx.html#overflow-clipping) for intervening static boxes. Floats, flex and grid formatting contexts retain their previous boundaries. Initial viewport positioning remains unverified.

### Grid placement and checks against upstream examples

[Numbered items](../tests/test_grid_implicit_rows.c) retain their lines when the grid generates [implicit auto rows](https://www.w3.org/TR/css-grid-1/#implicit-grids). [Vertical spans](../tests/test_grid_row_span.c) contribute measured heights to automatic rows. A 168px item spanning a 40px row, an 8px gap and an automatic row leaves 120px for the last row. Spans across flexible or capped rows, percentage gaps and more than eight rows remain outside this sizing pass.

The [mixed placement tests](../tests/test_grid_mixed_placement.c) check [row flow](https://www.w3.org/TR/css-grid-1/#auto-placement-algo) with automatic items, fixed rows, fixed columns and fully specified cells. The engine reserves definite areas before placing items with a fixed row, then searches for automatic rows. Explicit areas may overlap. Dense placement restarts the search at the beginning. The mixed pass supports up to eight columns and 256 rows with nonnegative resolved indices. Definite and automatically placed multi-column spans support whole-pixel fixed tracks and a bounded flexible case. The flexible case includes unequal factors and a simple text minimum for a single-track item. An explicit zero minimum or hidden overflow can release that minimum. [Clipped overflow](../tests/test_overflow_kind.c) preserves it. Automatic spans search for enough adjacent free cells and move to the next row when necessary.

A local Chrome 159 comparison used 200 grids each for definite plus automatic items, additional column locks, additional row locks, both kinds of locks, definite two-column spans and automatic two-column spans. The first group already matched. The remaining groups had 199, 200, 200, 200 and 200 mismatches before the corresponding placement changes. All 1,200 grids matched afterward. This corpus uses uniform 12px columns, 10px rows and integer gaps.

In column flow the same search operates on up to eight rows and 256 columns. The [mixed span cases](../tests/test_grid_mixed_placement.c) use whole-pixel fixed rows. Transposing the Chrome comparison reproduced 796 mismatches in the four unit groups and 400 more with definite and automatic two-row spans. All 1,200 matched after the change. Explicit rectangles can also span multiple fixed columns. A locked row with an automatic column span searches for a contiguous run of cells, as does the transposed case with a locked column.

Automatic spans across rows reserve every cell in the rectangle, including collisions in later rows. Column flow transposes this search. The bounded implementation requires fixed whole-pixel tracks on both axes for partially placed spans along the flow direction. A Chrome 159 comparison used 200 cases apiece for a free two-track span, a span locked on the other axis and a 2×2 rectangle in each direction. All 1,200 failed before the change and matched afterward. The boundary tests place a final two-track span ending at the 256th track.

Two offline adapters exercise fixtures from the [pinned revision](#pinned-reftest-baseline). They run independently of the 330 static reference pairs and do not execute upstream scripts.

- The [column adapter](../tests/test_wpt_grid_spans.c) reads an eight-grid excerpt, supplies the applicable support styles and uses deterministic text metrics. It checks 28 annotated child sizes at each of two zooms. Mixed fixed and automatic column sizing reduced the mismatch count from 20 to zero.
- The [growth adapter](../tests/test_wpt_grid_growth.c) checks the [original page](../third_party/wpt/css/css-grid/layout-algorithm/grid-spanning-items-unspanned-track-growth-limit-001.html) at 100% and 200% zoom. A second layout adds empty probes that reveal the inner edges at 100px and 225px. With the second item starting at 50px and the grid ending at 350px, both axes give tracks of 50px, 50px, 125px and 125px. A local control changing 300px to 299px produced 19 mismatches.

The [padding reftest](../tests/test_wpt_grid_padding.c) loads an additional [unmodified pair](../third_party/wpt/css/css-grid/layout-algorithm/grid-spanning-item-with-paddings-auto-columns-001.html) and the pinned [grid stylesheet](../third_party/wpt/css/support/grid.css) through an in-memory site provider. It checks every reference pixel against the expected gray rectangle and blue and purple markers. The two pages matched at both backing densities. Increasing the bottom padding by 1px produced 1,000 pixel differences. This pair runs separately because the static runner assumes self-contained pages.

### Theme changes and multi-element updates

The [custom property tests](../tests/test_css_var.c) cover inheritance, case-sensitive names, cascade priority, nested fallbacks, dependency cycles and invalid values. The engine stores computed values for one restyle. It limits local custom properties to 64, text to 4,096 bytes and recursive expansion to depth 32. Custom names must be unescaped. Substitution currently covers color, [background color](../tests/test_css_var_background.c), [width and height including minimums and maximums](../tests/test_css_var_sizes.c), [individual margin and padding sides](../tests/test_css_var_spacing.c), and [margin and padding shorthands](../tests/test_css_var_spacing_shorthand.c). The [gap tests](../tests/test_css_var_gap.c) cover the shorthand and both longhands in grid and flex layout. The [inset tests](../tests/test_css_var_inset.c) move an absolute box through a class change. The [font tests](../tests/test_css_var_font.c) check inherited line heights and font-relative dimensions when custom properties change. The spacing test checks a box moving from x = 10px to x = 20px as its painted width grows from 26px to 32px and then restores it at both zooms and backing densities.

Variables also work in the supported [background image](../tests/test_css_var_background_image.c) and [background shorthand](../tests/test_css_var_background_shorthand.c) forms. The [explicit tracks](../tests/test_css_var_grid_tracks.c), [implicit tracks](../tests/test_css_var_grid_auto.c) and [grid-template shorthand](../tests/test_css_var_grid_template.c) tests change both axes. Longhands compete separately in the cascade, and changing the template preserves implicit track rules. The [grid line](../tests/test_css_var_grid_line.c), [axis shorthand](../tests/test_css_var_grid_line_shorthand.c) and [grid area](../tests/test_css_var_grid_area.c) tests cover negative lines, spans and component overrides.

The [display regression](../tests/test_css_var_display.c) switches a custom property between grid, flex, block and none, then restores the original pixels and link targets. The [automatic flow regression](../tests/test_css_var_grid_flow.c) checks both orientations. A [mixed placement control](../tests/test_grid_mixed_placement.c) switches two spanning cards between sparse and dense row flow. The final item moves into the gap at (20, 0) and returns to (20, 10) after restoration.

Variable substitution also covers [position and visibility](../tests/test_css_var_position_visibility.c), [flex-flow](../tests/test_css_var_flex_flow.c) and [alignment properties](../tests/test_css_var_alignment.c). The shorthand components retain their own cascade priorities. A grid switching to centered items moves two 10px squares from (0, 0) and (40, 0) to (15, 15) and (55, 15).

A trusted script can stage class and text edits on [up to 32 eligible elements](../tests/test_script_batch.c) before a single flush. The [paint test](../tests/test_script_batch_paint.c) checks frame publication, link hits, rollback and reload. The normal viewer continues to ignore page scripts.

The [cycle tests](../tests/test_css_var_cycles.c) follow the [substitution algorithm](https://drafts.csswg.org/css-values-5/#substitution) and the [current Variables draft](https://drafts.csswg.org/css-variables-2/#using-variables). An unused fallback referencing its own property leaves the selected value intact. This agrees with Chrome 159 and differs from the older [dependency graph rule](https://www.w3.org/TR/css-variables-1/#cycles). A fallback inside a cycle cannot repair it. A property outside the cycle can still supply a fallback.

### Element navigation

Trusted scripts can follow [element links](../tests/test_script_traversal.c), read [children](../tests/test_script_children.c) on elements and the document, and check [parentElement and contains()](../tests/test_script_contains.c). Containment includes the receiver itself and charges a script step per parent link. Text nodes have no script wrappers. The [namedItem tests](../tests/test_script_named_children.c) follow the [DOM collection lookup order](https://dom.spec.whatwg.org/#dom-htmlcollection-nameditem). An earlier name wins over a later matching ID. Chrome 159 preferred the later ID in that case.

The [node name tests](../tests/test_script_node_names.c) distinguish HTML tag casing from XHTML and check node type and name. The [root tests](../tests/test_script_node_root.c) cover parentNode, ownerDocument, getRootNode() and isConnected on the supported attached tree. Detached nodes and shadow roots remain outside the binding.

Trusted [setAttribute](../tests/test_script_set_class_attribute.c), [removeAttribute](../tests/test_script_remove_class_attribute.c) and [toggleAttribute](../tests/test_script_toggle_class_attribute.c) calls support only class writes on eligible elements. Removing a class attribute makes the presence selector stop matching. Setting the attribute to an empty string preserves that match. Failed transactions restore the earlier state, and links retain their original destinations.

The [name lookup tests](../tests/test_script_name_collection.c) cover a live document list matched by the name attribute, including non-form elements. An ID alone does not qualify. The current binding cannot insert nodes or edit names, so membership changes for name and tag searches remain untested.

The [live class collection](../tests/test_script_class_collection.c) follows pending class changes before publication. A failed flush restores its earlier membership. The [tag collection](../tests/test_script_tag_collection.c) supports the wildcard and ASCII case folding for HTML. The supported XHTML subset compares exact names. Both include the root for a document search and exclude the receiver for an element search. Reads walk the tree under the script step budget. Quirks-mode matching, foreign namespaces, named property access and iterators remain open.

### Calculated widths

The [width tests](../tests/test_calc_width.c) cover [calc()](https://www.w3.org/TR/css-values-4/#calc-func) for width, min-width and max-width. The [math tests](../tests/test_calc_math.c) cover nested sums, parentheses, multiplication by a scalar and division by a nonzero scalar. Addition and subtraction require whitespace around the operator. The engine keeps the percentage until it knows the containing block, applies the zoomed pixel offset and clamps the result at zero before snapping the edges. Mixed expressions retain hundredths of a percent up to ±1,000% and an offset from −4,096px through 4,095px. The parser limits nesting to 32 levels and 64 numeric terms. It rounds final absolute coefficients to whole CSS pixels. Font-relative and viewport units within calculations remain open.

The local Chrome 159 comparison checked 160 cases apiece for width, minimum width, maximum width, right-aligned absolute boxes and a pixel term supplied by a variable. The number of mismatched painted spans fell from 772 to zero across 800 cases. The regression also checks flex and grid children, box sizing, invalid syntax, and repaint after a class and viewport change at two zooms and backing densities.

### Calculated heights and offsets

The [height tests](../tests/test_calc_height.c) extend the same arithmetic to height and its minimum and maximum. When the parent has indefinite height, the percentage component of a cyclic minimum contributes zero and the pixel term still applies. The 800-case Chrome 159 height comparison went from 748 mismatches to zero. The six pinned block-size pairs include a 300px descendant painting through shorter document boxes with visible overflow.

The [inset tests](../tests/test_inset_percent.c) cover signed lengths and percentages, inheritance, variables and centering between fractional edges. Mixed offsets retain the percentage component even when it cancels to zero. Their whole-pixel coefficient ranges from −1,024 through 1,023. When opposing offsets cross, the [inset-modified containing block](https://drafts.csswg.org/css-position-3/#resolving-inset-overconstraint) shrinks to zero before automatic margins resolve.

A Chrome 159 comparison at a common origin covered 160 cases per side for relative and absolute positioning, plus 160 centered and 160 percentage-sized boxes. Mismatches fell from 1,595 to zero across 1,600 cases. Eight additional pinned offset pairs now match at both backing densities. A local control shifting the first blue strip by 1px produced six different pixels at 1× and 24 at 2×.

### Calculated spacing and text indentation

The [spacing tests](../tests/test_percent_spacing.c) resolve all four [margin and padding percentages](https://www.w3.org/TR/css-box-3/) against the containing block’s inline size. Margins allow negative results and use the same mixed range as offsets. Padding clamps to zero and uses the width range. With a 285px containing block, two paddings of `calc(12.5% + 15px)` add 101.25px to a 23px content width. Snapping once paints a 124px box. Rounding the two sides separately would paint 125px.

A Chrome 159 comparison covered 1,600 boxes with calculated sides, shorthands and custom properties. There were 1,525 mismatches before support and 116 after the first implementation. Correcting far-edge ties and retaining the fractional padding remainder brought that to zero. Both pinned block spacing pairs now match at 1× and 2×.

The [gap tests](../tests/test_percent_spacing.c) start with two 20px rows and a gap of `calc(10% + 10px)`. Both grid and flex measure a 50px container when its height is automatic. In grid the second row starts at 35px after resolving the percentage against that height. In a flex column it starts at 30px. A local Chrome 159 comparison covered 1,600 cases across both axes, including automatic heights and max-content grid widths. The mismatch count fell from 1,160 to zero.

The [first-line tests](../tests/test_text_align.c) apply [text-indent](https://www.w3.org/TR/css-text-3/#text-indent-property) to the block’s own content width. The calculation survives inheritance, including when a variable is missing. The pinned block indentation test went from 26,122 mismatched pixels to zero. Intrinsic indentation of floats containing inline blocks and font-relative terms in calculations remain open.

### Gradient stop comparisons

[Repeated gradient tiles](../tests/test_gradient_repeat_phase.c) keep the fractional position on each repeating axis. A four-band Chrome 159 comparison with 17px tiles at 25% and 75% positions reduced pixels differing by more than one channel level from 44,800 to 2,400 at 1× and from 179,200 to 4,800 at 2×. Those errors clustered within a quarter of a physical pixel of a tile boundary. The largest channel differences increased from 61 to 64 and from 124 to 128.

[Tile seam filtering](../tests/test_gradient_repeat_seam.c) now blends the last and first samples across repeated horizontal and vertical linear gradient tiles. In the same fixture, peak channel error fell to one at each density. Exact comparison still finds 22,850 differing pixels at 1× and 51,760 at 2×. Separate controls still show larger differences at interior hard stops, color hints and with round repetition.

The [gradient tests](../tests/test_gradient_direction.c) resolve calculated stops against the full gradient line before clipping. A 21px-wide box keeps the same transition when repainted as two tiles. The pinned calculation pair went from 249,451 differing pixels to zero. Moving its first hard edge by 1px in a temporary copy produced 100 differing pixels at 1× and 400 at 2×.

The [double-position pair](../third_party/wpt/css/css-images/multiple-position-color-stop-linear-2.html) matches a six-stop reference. Its original mismatch covered 50,000 pixels across both densities. A Chrome 159 control with eight horizontal bands, reversed directions, repeating gradients and negative positions matched all 102,400 pixels after the change. The [horizontal case](../third_party/wpt/css/css-images/multiple-position-color-stop-linear.html) now matches its reference with a 50px blue left border. The difference dropped from 50,000 pixels to zero. Narrowing that border to 49px in a temporary copy produced 200 differing pixels at 1× and 800 at 2×. Eight boxes with single sides, asymmetric widths and background clipping matched Chrome on all 102,400 pixels.

Wider stop positions initially broke the small-document [memory limit test](../tests/test_limits.c). Packing internal style flags restored the Mac node size to 840 bytes and the style size to 540 bytes. The test retains its original 32 KiB ceiling.

### Empty inline blocks

[Inline block tests](../tests/test_inline_block.c) exercise explicitly sized, childless boxes in normal flow. These use the [bottom margin edge as their baseline](https://www.w3.org/TR/CSS22/visudet.html#leading). Changing a class removes a box and reflows the following links. The transparent link originally had no clickable area. A transparent fill now records its full border box for hit testing. The [text flow tests](#inline-blocks-in-text-flow) extend this to automatic dimensions and a direct text child.

Across four columns of margins, padding, borders, percentages, wrapping and mixed heights, Chrome differences fell from 86,320 pixels to zero out of 102,400. The tiled conic gradient pair went from 96,000 differing pixels to zero. Changing one tile dimension from 20% to 19% in a temporary copy produced 11,000 differences at 1× and 44,000 at 2×.

### Placement, variable substitution and script updates

The [mixed placement tests](../tests/test_grid_mixed_placement.c) include implicit tracks before the explicit grid on either axis. Both dense and sparse placement use the same origin. Both orientations can span up to eight auto or fixed tracks on the placement axis, including repeating implicit patterns such as `20px auto` and absolute gaps. Row flow also handles flexible columns with factors below one, simple text minimums and fixed or percentage `minmax()` floors. Single-column items in normal flow or with relative positioning also support fixed pixel padding, borders, horizontal margins of either sign or auto, widths, minima and maxima, including on tracks with a min-content floor. Relative offsets follow alignment and stretch. Auto-height items with positioned descendants remain limited. General intrinsic content spanning multiple flexible columns remains outside this path.

Custom properties now affect [stacking order](../tests/test_css_var_z_index.c), [flex sizing](../tests/test_css_var_flex.c), [order](../tests/test_css_var_order.c), [float, clear, box sizing and overflow](../tests/test_css_var_box.c) [text layout](../tests/test_css_var_text.c) and [decoration lines and colors](../tests/test_css_var_decoration.c). In the supported [CSS Text shorthand](https://drafts.csswg.org/css-text-3/#text-align-property), setting `text-align` resets `text-align-last` to `auto`. Chrome 159 kept an earlier last-line alignment in that case.

[Attribute selectors](../tests/test_selector_attribute_namespace.c) accept explicit empty and wildcard namespace prefixes for represented attributes. Bound namespace prefixes remain unsupported.

[Language selectors](../tests/test_selector_lang.c) match an inherited language identifier or its hyphenated subtags, ignoring ASCII case. An empty language attribute stops inheritance. Quoted ranges, lists and wildcards remain open. The XHTML reader rejects namespaced attributes such as `xml:lang`.

[Enabled and disabled selectors](../tests/test_selector_disabled.c) check control attributes and ancestor fieldsets, including the first legend exception. [Required and optional controls](../tests/test_selector_required.c) use the loaded attributes and input type. [Read-only and read-write selectors](../tests/test_selector_readonly.c) reflect loaded attributes and inherited editability. The host lacks editing support for some of these elements. Selector matching for disabled ancestors extends beyond the current host behavior for activation and picking options.

[Attribute presence](../tests/test_script_has_attributes.c) reflects staged class changes, including removal of the last attribute. [Namespace reads](../tests/test_script_attribute_ns.c) support `getAttributeNS` and `hasAttributeNS` for ordinary attributes and the XHTML root's default namespace declaration. Local names are case-sensitive. General XML namespaces and foreign elements remain open.

The trusted test host exposes [read-only dataset properties](../tests/test_script_dataset.c). A [computed key](../tests/test_dataset_paint.c) can choose the next class for a card on click. Both `element.dataset.fooBar` and `element.dataset["fooBar"]` read `data-foo-bar`. Computed keys support Unicode and primitive conversion. Missing entries return `undefined`. The host rejects writes and protected keys such as `__proto__`. XHTML still exposes source names containing uppercase ASCII. [Sparse arrays](../tests/test_script_array.c) preserve holes, grow on indexed writes and discard higher indices when length shrinks. [Array.isArray](../tests/test_script_array_dom.c) distinguishes arrays from DOM collections. DOM timers, event listeners and microtasks [require script callbacks](../tests/test_script_array_callbacks.c). [Attribute name snapshots](../tests/test_script_attribute_names.c) preserve source order and move a removed and re-added class attribute to the end. Each call returns a fresh array. Direct [push and pop calls](../tests/test_script_array_methods.c) operate on actual arrays. [Search tests](../tests/test_script_array_search.c) distinguish a hole from explicit `undefined` for `indexOf`. [Slice](../tests/test_script_array_slice.c) preserves holes in a shallow copy. [Join](../tests/test_script_array_join.c) accepts the supported primitive conversions, with object and fractional number formatting still unavailable. [Array.from](../tests/test_script_array_from.c) copies arrays, [string code points](../tests/test_script_array_from_string.c) and supported indexed DOM collections, materializing holes as undefined values. [Mapping callbacks](../tests/test_script_array_from_mapper.c) receive each value and its index. A callback that removes the first matching class changes which elements a live collection visits. A static query still visits the original elements. Chrome agreed on all three collection mutation controls, and Node agreed on 30 array and string cases. For [plain array-like objects](../tests/test_script_array_from_object.c), `Array.from` reads the length once and fetches each indexed property as it goes, including changes made by the mapper. Missing indices become explicit `undefined` values. Numeric and boolean sources produce empty arrays. Nineteen focused cases matched Node v24.18.0. Object-valued length coercion, generic iterators and non-undefined `thisArg` remain open. [Array.prototype.at](../tests/test_script_array_at.c) accepts a negative index relative to the current length. [Array.prototype.reverse](../tests/test_script_array_reverse.c) prepares replacement keys for stored indices before publishing changes, preserving holes and leaving the original intact on cancellation. Calling [Array()](../tests/test_script_array_constructor.c) with a single number creates a sparse array of that length. Other argument lists provide the elements. [Lexical for-of loops](../tests/test_script_for_of.c) support a single let or const binding over arrays, [Unicode strings](../tests/test_script_for_of_string.c), [static and live NodeLists](../tests/test_script_for_of_nodelist.c) and [live class tokens and element collections](../tests/test_script_for_of_collections.c). Loop steps read the current length. The `new` operator, generic receivers for array prototype methods, the prototype object, general iterators and closure capture of iteration bindings remain outside this subset. Invalid lengths currently raise a type error instead of a range error.

### Inline blocks in text flow

A static `inline-block` with ordinary inline text participates in wrapping as one item. Nested inline runs with matching font metrics can share an automatic width. An explicit width allows mixed font sizes and explicit line breaks. A nested label comparison with Chrome fell from 62,615 differing pixels to zero out of 102,400. Ordinary text uses [shrink-to-fit sizing](https://www.w3.org/TR/CSS22/visudet.html#inlineblock-width) for automatic width. The [baseline](https://www.w3.org/TR/CSS22/visudet.html#leading) follows the last line inside the box, or the bottom margin edge for clipped or empty boxes. The [inline-block tests](../tests/test_inline_block.c) cover reflow after a class change, text offsets, links, margins, zoom and partial repaint. A Chrome comparison with clipped labels at two densities fell from 62,615 differing pixels to zero out of 102,400. The labels used the background color for text to isolate box geometry from font rasterization.

An early run broke 12 checks in the [flexible grid column fixture](../tests/test_wpt_grid_col_flex.c) because a nested fixed-width inline block lost its intrinsic contribution. Counting its outer width when it is the sole item restored the expected track sizes. A fixed width now allows direct static block children and their last in-flow baseline. Deeper block nesting, positioned inline blocks, replaced descendants and full intrinsic measurement of preserved whitespace or complex scripts remain open.

Static `inline-flex` and `inline-grid` containers use the same line breaking and hit testing as other atomic boxes. The [regressions](../tests/test_inline_block.c) exercise automatic widths, row and column flex directions, grid tracks, link targets and a change between formatting modes. They track the first laid-out item’s first line through alignment, or synthesize a baseline at its bottom border. [Flex](https://www.w3.org/TR/css-flexbox-1/#flex-baselines) and [grid](https://www.w3.org/TR/css-grid-1/#grid-baselines) baseline groups and explicit placement that changes which item supplies the baseline still need work. [Normal-flow blocks inside an inline flex item](../tests/test_inline_flex_block.c) preserve inline placement and link hit testing in both flex directions. Descendant layers, nested grids, nested flex containers and replaced children use block fallback. Intrinsic widths cover simple fixed and text items with fixed gaps. Complex flex bases and cyclic sizing remain open.

[Paired display values](../tests/test_css_var_display.c) combine `inline` or `block` with `flow`, `flow-root`, `flex` or `grid` in either order, following [CSS Display](https://www.w3.org/TR/css-display-3/#the-display-properties). The checks include literal and variable-supplied values, CSS-wide resets, inheritance, duplicate keywords and invalid pairs. A mixed page with both keyword orders matched all 102,400 pixels after previously differing at every pixel.

Two 320×64 comparisons against Chrome used eight links per column, fixed and automatic widths, gaps, padding, sorting and alignment. At 1× and 2× combined, each page went from 102,400 differing pixels to zero. One page used flex and the other used grid.

For atomic inline boxes, [vertical alignment](https://www.w3.org/TR/CSS22/visudet.html#propdef-vertical-align) supports `baseline`, `top`, `bottom`, `text-top` and `text-bottom`. The first pair of edge alignments follows the available line box. The text edges use the parent font metrics. Tests cover variable substitution, inheritance, a taller box on either edge, line breaks and hit testing. In four rows of mixed box sizes, margins and borders, differences from Chrome fell from 24,000 pixels to zero out of 102,400. Signed offsets support absolute lengths, `em`, `rem` and percentages of the declaring element’s own line height. Offsets retain hundredths of the specified unit, within the parser’s numeric limits. The shift comparison with Chrome went from 38,800 differing pixels to zero at two densities.

For `vertical-align:middle`, the center of the box sits half the parent font’s x-height above the baseline. The [SrvrUI atlas](../src/srvrui/atlas.c) supplies the lowercase x measurement. Hosts without it use the [half-em fallback](https://www.w3.org/TR/css-values-4/#ex). A comparison with Chrome using Arial went from 25,360 differing pixels to 680 out of 102,400. Some rows still differ by a pixel as line heights accumulate across different font metrics. Alignment of ordinary nested text runs, subscript and superscript alignment remain open.

### Flex card galleries

[Fixed-width child blocks](../tests/test_flex_block_cards.c) contribute their largest outer width to simple row flex items. Three cards with 90px contents and 10px gaps now wrap after two items in a 220px gallery. Previously each card occupied a full row. With only 70px available, `overflow:clip` keeps the 90px automatic minimum and `overflow:hidden` allows shrinking to 70px.

[Cards with block text](../tests/test_flex_text_cards.c) use the widest child contribution for each intrinsic size. For a 70px block stacked with a title, a 50px longest word and a 105px unwrapped title plus 16px of horizontal edges give the card a 70px minimum and a 121px preferred width. A 252px gallery with a 10px gap fits two cards per row. The [rendering test](../tests/test_flex_text_cards_paint.c) checks the pixels and link targets at both zooms and densities. Percentage widths, cyclic edges, floats and positioned children remain outside this path.

[Image cards](../tests/test_flex_image_cards.c) can take their intrinsic width from a loaded block image or an isolated inline image. A 64×32 bitmap with a title in a 220px flex row produces two 105×52 cards and wraps the third. The tests check actual bitmap pixels and link hits at both zooms and densities. Missing images, adjacent inline images and cyclic dimensions retain the fallback. Direct decoded images in a row can also wrap alongside other items when their main size stays fixed. In a 140px row with 10px gaps, three 64×32 images now land at (0, 0), (74, 0) and (0, 42), matching Chrome. Previously the second image started at (0, 32). Natural images can also grow or shrink with a row. A 64×32 image grows to 100×50 in a three-item 300px row. In a 90px row, the automatic minimum keeps it 64px wide unless allowed to shrink, for example with `min-width:0`. In that case it reaches 30×15. Cross-axis stretch can expand the image to match a taller sibling. In a single row with definite height, stretching transfers the available height through the image ratio before flex distribution. For instance, a natural 64×32 image in an 80px row starts at 160px wide. Wrapping with definite height and maximum-height stretch constraints remain open.

### Initial disclosure and dialog rendering

The [flow content defaults](https://html.spec.whatwg.org/multipage/rendering.html#flow-content-3) include block layout for `address`, `search`, `legend`, `hgroup` and open dialogs. Closed dialogs and data lists start hidden. Author display rules can override those defaults. [Disclosure checks](../tests/test_disclosure.c) cover pixel bands, hit testing, focus traversal and plain text before and after a class change.

A closed [details element](https://html.spec.whatwg.org/multipage/rendering.html#the-details-and-summary-elements) exposes its first direct summary. The engine currently skips the remaining child boxes during layout, while keeping the DOM intact. An open element uses ordinary source order. Summary markers, generated fallback labels, interactive toggling, shadow slots, modal behavior and default dialog positioning remain open.

### Preferred aspect ratios

[Box sizing tests](../tests/test_aspect_ratio.c) cover [CSS aspect ratios](https://www.w3.org/TR/css-sizing-4/#aspect-ratio) on non-replaced boxes. Automatic height follows the constrained width, and a definite height can supply the width. Ordinary ratios use the specified sizing box. Ratios paired with `auto` use the content box. Percentage children use the resulting definite height. The tests distinguish default grid alignment from explicit stretch, and check live updates at two zooms and densities.

[Flex sizing](https://www.w3.org/TR/css-flexbox-1/#algo-main-item) now transfers definite cross sizes into the content basis. A row can also get that size from single-line stretch. The tests exercise `flex-basis:content`, automatic minima, percentage heights, and explicit stretch versus normal alignment in grid tracks. The new grid and flex cases moved from 2 to 17 passing [static pairs](../tests/test_wpt_baseline.c), eliminating 630,000 differing pixels at both densities combined. The Chrome flex page went from 64,800 differing pixels to zero. A wider 84-file exploratory run moved from 45 to 62 pixel matches. That run includes cases with unavailable image dependencies.

In a [wrapped flex column](../tests/test_column_wrap_ratio.c), final height distribution can change an item's preferred width. A 50px square growing to 100px now paints at 100px wide, including its full-width child, while the outer inline flex container stays 50px wide. The two new upstream cases removed 75,000 pixel differences at both densities combined. Reducing the available height by one pixel reintroduced 995 differences per case.

This pass handles definite-height forward wrapping with up to 256 auto-width ratio items and 4,096 traversed nodes. It measures in a temporary arena and emits final geometry after distribution. Relative positioning and stacking are covered. Absolute descendants, floats, controls, images, nested flex and grid layouts and percentage item margins or width constraints use the earlier path. A comparison of 472 integral inline-flex geometries reduced failures from 466 to 174, including remaining intrinsic width errors across wrapped lines.

A definite-height forward column with non-stretched items can also recompute ratio widths without wrapping. In [flex case 038](../third_party/wpt/css/css-sizing/aspect-ratio/flex-aspect-ratio-038.html), [flex base sizing](https://www.w3.org/TR/css-flexbox-1/#algo-main-item) ignores the 100px minimum height. The two 1px bases receive 99px of growth each. The pinned green-square reference now matches at both densities, down from 49,500 differing pixels. Our Chrome control measured 149.5px and 50.5px instead. We kept the pinned expectation. In a separate sample of 210 integer geometries, mismatches with Chrome fell from 109 to 21. Allowing a stretched item to shrink to the line width within its width limits reduced that to 8. A larger sweep of 1,063 integer layouts went from 88 mismatches to 38 with this stretch adjustment and had no new failures. The [minimum-height controls](../tests/test_column_ratio_min_growth.c) retain the unclamped flex base across seven variants at two zoom levels. For the 1:2 ratio item with a 40px minimum, this yields 20 × 40px while Chrome 159 gives 25 × 50px. Applying the minimum during base measurement would conflict with the pinned expectation.

For empty ratio items with fixed main sizes, the maximum intrinsic inline width of a wrapped column flexbox includes each column and the gaps between them. The minimum keeps the widest single contribution. A bounded Chrome comparison reduced geometry mismatches from 125 to 31 in 500 integer cases. All 500 matched when measured relative to the container. The 31 absolute offsets were sensitive to quirks mode and synthetic font metrics, so they do not establish a baseline alignment defect. Including fixed nonnegative margins in line breaking and intrinsic widths reduced mismatches from 157 to zero in a separate sample of 477 integer cases. Negative, percentage and automatic margins stay outside this path. Fixed padding and borders participate in line packing and intrinsic width for both sizing boxes. Two further sets of 479 and 404 integer geometries matched Chrome. Supporting fixed minimum heights resolved the remaining 95 of 472 mixed integer examples. Fixed minima and maxima also matched in two further sets of 530 and 554 cases. In definite-height containers, percentage and calculated limits resolve against the content height. This reduced 484 mismatches to zero in 529 combined cases. Percentage and calculated padding remain outside the new measurement path.

For empty ratio items with an automatic minimum height, the [wrapped column tests](../tests/test_column_wrap_ratio.c) cover line packing with a specified height and maximum width. Chrome disagreements dropped from 128 to 2 among 460 integer layouts and from 280 to 4 among 1,072 mixed layouts. The first two remaining cases have the expected parent width but different item geometry for padded border boxes.

A fixed minimum width can raise the automatic minimum height of an empty ratio item. With a definite height, wrapping now respects that transfer and the specified and maximum height caps. In a 60px column, two 40px squares with 60px minimum widths and a 10px gap occupy two columns totaling 130px. The [layout and paint checks](../tests/test_column_wrap_ratio.c) cover explicit zero minima, definite flex bases and items taller than their container. Five sets of 1,099 to 1,172 integer layouts now agree with Chrome. A separate 1,160-case block flex comparison went from 263 mismatches to zero. Fractional cases were excluded.

For an unconstrained auto-height inline flexbox with a wrapped column of empty fixed-height ratio items, the natural height supplies the available space. Percentage constraints keep their indefinite basis. In 571 integer layouts Chrome differences fell from 508 to zero. A further 1,131 cases went from 993 to three differences for border-box items with edges. Parent height constraints keep the earlier layout path.

Including padding and borders when transferring a zero content width through a border-box ratio closed the three remaining cases and the two earlier sets of two and four differences. With 14px of horizontal edges, a 1:2 border-box ratio needs at least 28px of outer height. A 20px maximum height can still cap the result. All 686 integer examples in a separate asymmetric edge comparison matched Chrome after this fix.

Static block descendants can also take part in auto-height column relayout. [Nested link tests](../tests/test_column_wrap_ratio.c) cover a fixed child, a full-width child and a double-width child clipped to its parent. Fixed-child differences fell from 952 to 91 among 1,029 integer cases. A percentage-width comparison went from 479 to 378 differences among 1,117 cases. A later correction included the width of fixed empty block children when the ratio item has an automatic minimum width. With a 20px child, 10px of horizontal edges and a zero maximum height, the parent now measures 30px. With an explicit zero minimum width it stays at 10px. That left nine differences in the original fixed-child comparison. Two wider-child comparisons improved from 273 to 33 differences among 1,192 cases and from 688 to 71 among 1,200 cases. Text, positioned descendants, nested ratios and percentage heights remain outside this path. Visible overflow and positioned link layers still have known discrepancies.

When a percentage flex basis resolves to content in an auto-height column, percentage children can depend on the intrinsic width being measured. Resolving that cycle fixed all remaining 378 differences in each of the 100% and 200% child-width comparisons. Accounting for fixed child widths in the automatic height minimum also closed the nine original fixed-child differences and both wider-child sets. Measuring fixed widths through deeper descendants closed 82 differences in 1,029 nested cases. Applying the automatic minimum after measuring the content basis closed the last difference in 952 cases with margins, borders and padding. The [paint checks](../tests/test_column_wrap_ratio.c) distinguish a 0% basis, a 0px basis and an automatic basis.

The [logical size properties](https://www.w3.org/TR/css-logical-1/#dimension-properties) share cascade slots with physical dimensions in the supported horizontal writing mode. The tests cover minimum and maximum dimensions, source order, priority, variables and calculated sizes. This brought the exploratory count to 65 of 84. Three further upstream pairs went from 4,650,000 differing pixels to zero and joined the pinned suite. Vertical writing modes remain open.

[Logical margins](../tests/test_logical_margin.c), [padding](../tests/test_logical_padding.c) and [insets](../tests/test_logical_inset.c) map inline start and end to left and right, and block start and end to top and bottom. They compete with physical edges by priority and source order. The two-value shorthands also work after custom property substitution. The tests exercise 49 horizontal left-to-right cases and live class updates. The default body and figure margins remain zero.

[Logical borders](../tests/test_logical_border.c) use those same physical edges for horizontal left-to-right layout. Inline and block shorthands reset omitted components. Width, style and color pairs distinguish the start and end sides. The tests sample all four edges after variable substitution and live class changes. The supported border styles remain solid, none and hidden.

[Intrinsic grid tracks](../tests/test_grid_intrinsic_tracks.c) accept standalone `min-content` and `max-content` on explicit columns and rows. Text can wrap at the longest word in a minimum column. A maximum column can hold the whole line. These tracks keep the measured width when automatic tracks stretch. Explicit `minmax()` tracks also accept [max-content minima](https://www.w3.org/TR/css-grid-1/#algo-content) with pixel or flexible maxima. In 600 Chrome comparisons of row and column sizes including min-content controls, mismatches dropped from 270 to zero. The [padded column reference](../third_party/wpt/css/css-grid/layout-algorithm/grid-max-content-tracks-items-with-paddings-001.html) matched before and after parsing these keywords. Its fixed children could also align under automatic placement. Increasing the first left padding by one pixel caused 900 differences across both densities. The local text and ratio tests distinguish the keywords from automatic sizing.

Explicit [fit-content() tracks](https://www.w3.org/TR/css-grid-1/#valdef-grid-template-columns-fit-content) on either axis accept absolute lengths and percentages. A 15px word in a 30px line gives a 15px automatic floor. A 20px limit can narrow the column to 20px, and a 10px limit still leaves 15px. [Regression cases](../tests/test_grid_intrinsic_tracks.c) also exercise explicit minima, hidden versus clipped overflow, box edges, intrinsic widths and class changes. In local Chrome comparisons, 4,000 single-column text cases with synthetic metrics, 600 fixed-child cases, 3,360 constrained item cases and 1,200 intrinsic-width cases matched the measured dimensions. These samples overlap in behavior.

The [geometry adapter](../tests/test_wpt_grid_fraction.c) compares seven non-spanning columns from the [original test](../third_party/wpt/css/css-grid/grid-definition/grid-template-columns-fit-content-001.html) with their [reference grids](../third_party/wpt/css/css-grid/grid-definition/grid-template-columns-fit-content-001-ref.html) at two zooms using a one-em text advance. A temporary change to the 40px reference produced a 40px versus 41px failure. These checks exclude spanning items, markers, floats and vertical writing modes. They do not add a full static pair.

For a single stretched implicit row or a definite explicit row, the row height can supply the [intrinsic width of a ratio child](../tests/test_grid_ratio_child.c) through its containing item. All 210 implicit-row cases now match Chrome, including standalone content tracks. In 1,050 further comparisons with fixed or percentage rows, failures dropped from 956 to 70, then to 10 after transferring the percentage height before rounding the width. A child at 50% of another 50% in a 25px row still paints 7px tall where Chrome measures 6px. A separate set of 1,200 direct block sizes with percentage or calculated heights, padding and constraints went from 505 mismatches to zero. The [upstream grid case](../third_party/wpt/css/css-sizing/aspect-ratio/grid-aspect-ratio-041.html) went from 50,000 pixel differences to zero. Changing the grid height from 100px to 99px in a temporary copy produced 995 pixel differences over the two densities.

When several items occupy a single definite row in source or CSS `order` sequence, the engine measures a separate ratio contribution for each column. In a 292px grid with an 8px gap, a square child in a 112px row now reserves 112px and leaves the flexible neighbor 172px. Previously the first track measured zero and the neighbor covered most of the square. In 1,440 Chrome comparisons with the child on either side, mismatches fell from 998 to zero. The [regression](../tests/test_grid_ratio_child.c) also reorders two different ratios and a third item without one. This does not extend ratio measurement to spanning or explicitly positioned grid areas.

[Nested bitmap checks](../tests/test_grid_image_ratio.c) use a 2×1 local BMP. A 50px row gives the full-height image a natural width of 100px. Thirty cases covering intrinsic widths, floats, inline grids, explicit ratios, padding and constraints went from 30 failures to zero. They verify painted pixels and link targets at both zooms and densities. Direct replaced grid items remain outside this path.

The initial paint for [overflow auto and scroll](../tests/test_overflow_kind.c) clips excess content and allows a zero automatic minimum. This restored the previously passing [scrollable grid contribution](../third_party/wpt/css/css-sizing/aspect-ratio/grid-aspect-ratio-027.html) after adding ratio transfer. A column flex regression also checks that `overflow:clip` preserves the content minimum where `hidden` permits shrinking. Nested scrolling controls and scrollbar space remain open.

The parser accepts nonnegative decimal components with up to four fractional digits and a maximum of 32767. A reduced pair must fit a 15-bit numerator and 16-bit denominator. A zero component disables the ratio. Full intrinsic contributions, multicolumn layout and margin collapsing remain open.

[Loaded images](../tests/test_flex_image_cards.c) honor explicit ratios when either dimension is automatic. A 64×32 bitmap with a square ratio renders at 64×64. In a stretched 80px row it becomes 80×80. With `auto 1/1`, the same image retains its natural ratio at 64×32 and 160×80 respectively. These measurements agree with Chrome. Explicit pixel widths and percentage widths in definite pixel rows can participate in distribution. Calculated widths, percentage constraints and fractional automatic minimums still use fallback sizing. Packing the bounded grid counts and side masks kept the Mac node at 840 bytes and restored the existing memory-limit test.

A 320×64 Chrome comparison of sizing boxes, percentage children and constraints went from 76,960 differing pixels to zero across 1× and 2×. A second page exposed 29,440 differing pixels after the initial change. Respecting grid alignment and supporting direct blocks inside fixed-width inline blocks brought that to zero.

The [26 pinned block tests](../third_party/wpt/css/css-sizing/aspect-ratio) went from 1 pass and 25 failures to 26 passes. Together they had 3,978,000 differing pixels before the change and zero afterward. The initial implementation regressed [case 058](../third_party/wpt/css/css-sizing/aspect-ratio/block-aspect-ratio-058.html). An empty child with indefinite percentage height now contributes zero intrinsic width even when the parent has a maximum height. A wider local comparison of 56 files sharing the same reference went from 15 to 45 pixel matches. It includes script-dependent files rendered without running their scripts. Only the audited static pairs count toward the pinned suite.

[Language matching](../tests/test_selector_lang_validation.c) now rejects malformed ASCII subtags in supported `:lang()` identifiers. Two Chrome comparisons covering 1,233 cases went from 22 discrepancies to zero. Full language-range syntax and canonicalization remain open.

### Primitive strings and class updates

[UTF-16 checks](../tests/test_script_string_wellformed.c) support `isWellFormed()` and `toWellFormed()` on primitive strings. The latter replaces each lone surrogate with U+FFFD and preserves valid pairs. Node agreed on 126 cases. Embedded NULs remain valid in strings and are still rejected for DOM mutation.

[String repetition](../tests/test_script_string_repeat.c) copies UTF-16 units within the host memory and step limits. Negative or infinite counts raise a catchable [RangeError](../tests/test_script_range.c). [Array copying in reverse order](../tests/test_script_array_to_reversed.c) returns a new shallow array and fills holes with explicit `undefined` values. The methods matched Node on 102 string cases and 135 array cases. The host supports primitive strings and actual arrays here.

[Keyword property names](../tests/test_script_identifier_name.c) work after a dot. On actual arrays, [with](../tests/test_script_array_with.c) replaces one element in a new dense copy, accepting negative indices and raising `RangeError` outside the array. [copyWithin](../tests/test_script_array_copy_within.c) changes the original array, preserves overlap and removes destination properties when the source is a hole. Node comparisons matched on 108 and 120 cases respectively. A cancelled in-place copy can retain completed writes. The [paint test](../tests/test_string_split_paint.c) checks that failed script transactions still leave the visible page intact.

Trusted scripts can [read strings](../tests/test_script_string_at.c) using `at` and `codePointAt`, [extract ranges](../tests/test_script_string_extract.c) using `slice`, `substring` and legacy `substr`, and access a code unit with `charAt` or `charCodeAt`. Positions count UTF-16 units. The start and length arguments for `substr` matched Node on 225 cases. The [matching](../tests/test_script_string_search.c) and [index](../tests/test_script_string_index.c) cases exercise empty strings, surrogate halves, forward and reverse search. [Literal split](../tests/test_script_string_split.c) produces arrays and preserves empty fields. [Array concatenation](../tests/test_script_array_concat.c) preserves holes.

[Indexed reads](../tests/test_script_string_indexed.c) return a single UTF-16 unit for a canonical index and `undefined` outside the string. [Trimming](../tests/test_script_string_trim.c) uses ECMAScript whitespace. [Literal replacements](../tests/test_script_string_replace.c) handle the first or every match, with substitutions for the matched string, prefix, suffix and a dollar sign. A regression checks the work limit even when two-unit tokens repeatedly expand to empty strings and cross a charging boundary.

[String concatenation](../tests/test_script_string_concat.c) converts primitive arguments before copying the UTF-16 result. [Padding](../tests/test_script_string_pad.c) repeats and truncates the filler in UTF-16 units for `padStart` and `padEnd`. [Primitive text assignments](../tests/test_script_text_coercion.c) convert supported values on existing writable elements. Assigning `null` or `undefined` clears the text.

[Shift](../tests/test_script_array_shift.c) and [unshift](../tests/test_script_array_unshift.c) preserve sparse holes while moving entries. They matched Node on 135 and 189 cases respectively. Interruption can leave completed ordinary array writes in place. The host rejects an unshift past the array length limit with an early `RangeError`, before moving entries.

[toSpliced](../tests/test_script_array_to_spliced.c) returns a dense copy. [splice](../tests/test_script_array_splice.c) mutates the array and keeps holes in the returned range. Each method matched Node in 160 cases. The implementation is limited to actual arrays and checks the maximum result length before moving entries. If a runtime limit interrupts a mutation, completed writes can remain. [Visible class updates](../tests/test_string_split_paint.c) still require successful publication.

[forEach](../tests/test_script_array_foreach.c) captures the length, then visits present elements in order. Callback changes to later entries and deletions are visible. The interpreter resumes iteration after each ordinary call, using its existing exception and depth handling. The 42 sparse and mutation cases matched Node. [map](../tests/test_script_array_map.c) preserves holes in the returned array. [filter](../tests/test_script_array_filter.c) keeps the original selected value even if its callback changes the source slot. Each matched Node on 49 cases. [some and every](../tests/test_script_array_predicates.c) stop at the first decisive result and matched Node on 98 cases. [find and findIndex](../tests/test_script_array_find.c) visit holes as undefined and stop at the first match. All 98 Node comparisons agreed. [findLast and findLastIndex](../tests/test_script_array_find_last.c) follow the same rules in reverse and matched 98 further cases. These methods share iteration state stored only on active callback frames. This keeps the allocation limits for ordinary calls unchanged. Receivers must be actual arrays. The interpreter rejects a non-undefined `thisArg` because it lacks a `this` binding.

[NodeList.forEach](../tests/test_script_nodelist_foreach.c) passes the element, index and list to each callback. A static query keeps the original elements. The live list from `getElementsByName` captures the initial length, reads current entries and skips removed slots. The trusted script host allows class updates but cannot change names or tree membership. A synthetic host therefore reproduces Chrome's changing-slot traces in the interpreter. The [paint checks](../tests/test_string_split_paint.c) exercise both real lists during staged class updates and rollback. HTML collections do not expose this method. A non-undefined callback receiver remains unsupported.

[Nested array literals](../tests/test_script_array_literal_capacity.c) such as `[1,[2]]` could exceed the compiler's initial instruction estimate. The compiler now grows the table when needed, within a token-based bound. Memory accounting includes both arrays while copying. The copy checks cancellation and consumes execution steps. A failed evaluation leaves the existing realm usable.

[reduce and reduceRight](../tests/test_script_array_reduce.c) skip holes and start with the first present value in traversal order when the caller omits the initial accumulator. They matched Node on 150 cases. [flatMap](../tests/test_script_array_flatmap.c) skips holes in the source and flattens each returned array by one level, skipping holes in that level too. It matched Node on 125 cases. Array species and non-undefined callback receivers remain open.

[flat](../tests/test_script_array_flat.c) traverses actual arrays with an explicit stack. It skips holes at each visited level and preserves explicit `undefined`. It matched Node on 120 cases. [toSorted](../tests/test_script_array_to_sorted.c) returns a dense copy in stable UTF-16 string order. The mutating [sort](../tests/test_script_array_sort.c) puts explicit undefined values before holes. Each sorting method matched Node on 130 cases. Sorting supports default comparison with the existing primitive conversions. Custom comparators, object conversion and fractional number formatting remain open. Traversal and stable insertion sorting can take quadratic work and are subject to the runtime limits.

On actual arrays, [fill](../tests/test_script_array_fill.c) writes through holes and [lastIndexOf](../tests/test_script_array_last_index.c) skips them. A 1,000-case sparse-array comparison against Node passed in Debug and sanitizer builds. An interrupted fill can retain already completed writes. DOM updates still wait for successful publication.

A [scripted grid test](../tests/test_string_split_paint.c) uses splitting, trimming, indexing and replacement to stage class changes and checks the resulting paint and links across zoom and density changes. Failed commits preserve the previous rendering. Long copies and searches consume the script work budget. These methods currently support direct primitive string receivers and a subset of primitive conversions. Regular expression separators and custom split protocols remain open.
