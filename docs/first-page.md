# M1 acceptance specification

M1 opens one local HTML document in a native macOS window built with the latest SrvrUI and renders the same document through a headless path. The launch command is `./build/srvr-browser tests/fixtures/first-page.html`. The content viewport is the drawable page area, excluding window chrome. A sidebar, toolbar and visible scrollbar are not required.

## Fixture

The [test file](../tests/fixtures/first-page.html) contains this document. Its colors and spacing make the block boundaries easy to inspect. The final paragraph deliberately makes the narrow viewport scroll.

```html
<!doctype html>
<html>
<head>
  <title>Field Notes</title>
  <style>
    #banner { background-color: #17324d; color: #ffffff; padding: 16px; }
    .sheet { background-color: #eaf2ef; color: #17324d; padding: 16px; }
    .accent { color: #a33f2b; }
    .quiet { display: none; }
    p { font-size: 16px; }
  </style>
</head>
<body>
  <div id="banner">
    <h1>Field Notes</h1>
    <p>A small page, carefully made.</p>
  </div>
  <div class="sheet">
    <p>Welcome to <span class="accent">Srvr Browser</span>.</p>
    <p>Local pages &amp; simple ideas, from the first line to the last.</p>
    <p class="quiet">This text stays hidden.</p>
    <p>One<br>Two<br>Three<br>Four<br>Five<br>Six<br>Seven<br>Eight<br>Nine<br>Ten<br>Eleven<br>Twelve</p>
  </div>
</body>
</html>
```

## Supported document and style behavior

The accepted HTML subset includes a standards doctype, `html`, `head`, `title`, `style`, `body`, `div`, `h1`, `p`, `span`, `br`, text, comments and the `id`, `class` and `style` attributes. Text and attribute values decode `amp`, `lt`, `gt`, `quot`, `apos` and decimal and hexadecimal numeric character references. Metadata and style text are not painted. Script content is suppressed and never executed. Loading and rendering must not access the network or execute scripts. Links and JavaScript are outside M1.

Stylesheets support single type, `.class` and `#id` selectors. Inline style attributes participate in the cascade. Normal declarations and `!important` use CSS origin, importance, specificity and source order as applicable to the supported author styles. Grouping and combinators are outside M1. Inherited color and font size reach text descendants.

Supported declarations are `color` and `background-color` with `#rrggbb` values, `display` with `block`, `inline` or `none`, uniform block `padding` with nonnegative integral `px` values, and `font-size` of `16px` or `20px`. Invalid or unsupported declarations are ignored without preventing later valid declarations from applying. There is no required support for margin, width, border or the `line-height` property.

The initial canvas is white and text is black. Default margins and padding are zero. Default text is 16px except `h1`, which is 20px. Headings are not bold by default. `html`, `body`, `div`, `h1` and `p` generate blocks by default, and `span` is inline. `head`, `title` and `style` do not generate visible boxes. A `br` produces a forced line break. The default body has no painted background.

Blocks fill their available inline width and stack in document order. Padding reduces the space available to block content. Text is left to right, ASCII whitespace collapses to spaces, and words wrap within the available width. An unbreakable token wider than its line is clipped at the content edge. Line boxes accommodate the chosen font size and font metrics. A hidden element contributes neither paint nor layout.

## Fixture observations

At both 800 × 600 and 320 × 240 logical content pixels, the page begins at scroll offset zero. The top banner spans the viewport width, has a `#17324d` background and 16px padding, and contains white 20px heading text followed by white 16px paragraph text. The pale `#eaf2ef` sheet follows immediately below the banner and spans the viewport width. Its text is `#17324d` except for the `#a33f2b` accent. The hidden sentence is absent and reserves no space. The ampersand appears as `&`.

The banner's outer top-left and top-right pixels are `#17324d`. Its content starts 16 logical pixels from the left edge. The sheet's outer left and right edges are `#eaf2ef` wherever the sheet is visible, and its content starts 16 logical pixels from the left edge. Both backgrounds extend beneath their padding. These sample points must avoid text and any viewport edge antialiasing. Blocks have no gap between their painted backgrounds.

The twelve numbered words appear in order on twelve separate lines. Their line boxes do not overlap. The sentence beginning `Local pages` occupies one line at 800px and two lines at 320px, with `the` starting the second line. Other text items each occupy one line apart from the forced-break list. At 320 × 240 the document extends below the viewport and can be scrolled to reveal `Twelve`. At 800 × 600 all content is visible at offset zero.

The following expected logical-pixel measurements use the bundled SrvrUI font atlas at revision `7ddcbd3`. Its `desk_font_16` and `desk_font_20` line heights are 22px and 27px respectively. The sentence measures 455px at 16px, with 265px through `from` and 296px through `the`. Available content widths after padding are 768px and 288px. Recheck these measurements and the table when the bundled fonts or SrvrUI revision change. Exact glyph pixels and baselines are not golden pixel requirements.

| Evidence | 800 × 600 | 320 × 240 | Calculation |
| --- | --- | --- | --- |
| Banner height | 81px | 81px | 16 + 27 + 22 + 16 |
| Sheet height | 340px | 362px | 32px padding plus 14 or 15 lines at 22px |
| Document height | 421px | 443px | Banner plus sheet |
| Maximum vertical scroll | 0px | 203px | Document height minus viewport height, clamped to zero |

## Verification

Automated tests exercise the following outcomes with small targeted documents as well as the fixture.

- Parsing accepts the listed structure, comments, attributes and references, including decimal and hexadecimal references. Head content is not painted, and script content does not appear. Tests confirm that input cannot trigger network access or script execution.
- Selector matching covers type, class and ID, multiple classes and inline declarations. Conflicts cover specificity, source order, inline styles and `!important`, including inheritance to text. Unsupported selector forms do not accidentally match.
- Valid supported values apply. Invalid colors, negative or fractional padding, unsupported font sizes, unsupported properties and malformed declarations are ignored while subsequent valid declarations remain effective.
- Default block and inline behavior, `display` overrides, hidden subtree removal, nested padding, inherited properties, forced breaks and collapsed ASCII whitespace produce the specified layout. A word wraps at a space and an oversized unbreakable token is clipped.
- Headless renders at 800 × 600 and 320 × 240 logical pixels at both 1× and 2× backing scales preserve the same logical geometry, colors, line ordering and scroll range. Background sample regions are checked away from glyph edges. Output dimensions equal logical dimensions multiplied by backing scale.
- The fixture meets the stated box, line, visibility and scroll invariants. Tests check the stated atlas-based line and box metrics while avoiding exact glyph pixels.
- Missing or unreadable local files produce a useful diagnostic and a non-success result without a crash or hang. Ordinary invalid HTML recovers deterministically within the supported subset and remains renderable. Unsupported features are handled deterministically.
- Empty files, empty text, large but bounded input and long unbreakable text do not crash or hang. Document and resource limits are explicit. Breaching a limit reports an error and returns a non-success result.

Native acceptance uses the fixture in the macOS SrvrUI window. Set the content viewport to each specified size and compare the visible result with the observations above. Confirm the window title reflects `Field Notes`, the page is responsive, and its rendering agrees with the headless logical layout at the same size. At 320 × 240, mouse wheel and keyboard vertical scrolling reveal the final line, clamp at the document ends and allow return to the top. Repeat the relevant visual and input checks on 1× and 2× displays or equivalent backing-scale configurations when available.

Record the operating system, display scale, viewport sizes, test commands and results. Capture any unavailable scale or native input check as an unverified acceptance item. The [verification record](#m1-verification) distinguishes native and simulated checks. Architecture and sequencing are described in [architecture.md](architecture.md) and [implementation-plan.md](implementation-plan.md).

## Acceptance evidence

| Surface | Viewport | Scale | Required evidence |
| --- | --- | --- | --- |
| Headless | 800 × 600 | 1× | Geometry, colors and full-page visibility |
| Headless | 800 × 600 | 2× | Logical geometry and backing dimensions |
| Headless | 320 × 240 | 1× | Wrapping, clipping and scroll range |
| Headless | 320 × 240 | 2× | Logical geometry and backing dimensions |
| Native macOS | Both sizes | Available scales | Appearance, title and responsive window |
| Native macOS | 320 × 240 | Available scales | Wheel and keyboard scrolling in both directions |

## M1 verification

Tested the M1 working tree based on `2528b1c` with standalone SrvrUI `7ddcbd3`, macOS 26.6.2 on Apple Silicon, AppleClang 21, CMake 4.4.0 and SDL 3.4.12. The [build commands](../README.md#run-on-macos) use an isolated toolkit install. No changes to SrvrOS or its widget pin were needed.

| Check | Result |
| --- | --- |
| SrvrUI Debug | 46 of 46 tests passed |
| Browser Debug | 7 of 7 passed, including the SDL dummy window and CLI errors |
| Browser with AddressSanitizer and UndefinedBehaviorSanitizer | 7 of 7 passed |
| Release with separate SDL-free SrvrUI and viewer disabled | 5 of 5 passed. The headless page executable linked only libSystem dynamically. |
| Native SDL Cocoa | Window title, resize, redraw, focus, wheel and keyboard events, scroll clamping and close passed. The test sends synthetic events to an actual Cocoa window. No physical input or monitor transition was tested. |

The native harness checked the window's backing pixels against an offscreen repaint and saved window-surface captures. At both 1× and 2×, *Field Notes* measured 421 logical pixels tall at 800 × 600, and 443 at 480 × 320 and 320 × 240. The narrow view wrapped after “from” and reached “Twelve” at offset 203. A second document, [The night train](../examples/night-train.html), measured 538 and 802 pixels tall at the wide and narrow widths. Its narrow view reached offset 562.

Run the native check on a graphical macOS session with the SDL video driver unset. The final directory argument is optional and enables BMP captures.

```sh
mkdir -p build/review
./build/test_window tests/fixtures/first-page.html examples/night-train.html build/review
```

For the sanitizer run, configure a second browser build with `-DSB_SANITIZE=ON` and the same package prefix. For the SDL-free run, install a separate build of SrvrUI with `-DSRVRUI_BUILD_SDL3=OFF`, then point a fresh browser build at that prefix with `-DSB_BUILD_VIEWER=OFF`. Run CTest in each build. Windows, Linux and SrvrOS remain untested.
