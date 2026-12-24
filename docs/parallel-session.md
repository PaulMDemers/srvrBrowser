# srvrBrowser parallel session

## December 24 follow-up

The session starting at `25f2477` finished at `2c8e7a9`. Its schedule and dispatch table below are historical. The next pass landed parent and first-child top margins, fractional gap and grid item sizing, repeated gradient positioning and array-like `Array.from` sources. See the [implementation record](implementation-plan.md#signed-margins-and-overflow) and [grid tests](../tests/test_grid_item_percent_area.c).

The follow-up through `3dd7837` passed 444 Debug, 444 ASan/UBSan, 441 atlas, 409 viewer-disabled and 453 XPC desktop tests on macOS. All five runs retained every test from `2c8e7a9` and passed 330 pinned reftest pairs without skips. The portable archive passed 409 tests and standalone Release passed 60.

### Rendering results through `08f637a`

The pass starting at `b21df76` fixed the 2× grid stripes, the last two centered percentage cases, visible seams in the 17px repeated gradient and adjoining block sibling margins. See [grid geometry and density](implementation-plan.md#percentage-grid-tracks), [gradient measurements](implementation-plan.md#gradient-stop-comparisons) and [margin boundaries](implementation-plan.md#signed-margins-and-overflow).

| Chrome 159 comparison | Before | After |
| --- | ---: | ---: |
| 65px grid limits at 2×, differing pixels | 1,664 | 0 |
| Weighted grid at 2× across two zoom levels, mismatched cases out of 960 | 884 | 0 |
| Sibling margins across both densities, differing pixels | 13,600 | 0 |
| 17px tiles across both densities, pixels off by more than one channel level | 7,200 | 0 |
| 16 focused pages at two densities, exact frames | 27/32 | 30/32 |
| 29 older pages at two densities, exact frames | 43/58 | 43/58 |

The 16 pages include the original 13 plus the limits, sibling and gradient probes. The two remaining frames both show the 17px tile. Their 74,610 differing pixels have a maximum channel error of one. The older pages still have 81,928 differing pixels. These counts describe only the selected fixtures.

On macOS, all 447 Debug, 447 ASan/UBSan, 412 viewer-disabled, 444 atlas and 456 XPC desktop tests passed. A clean Git archive built without the viewer or CoreText passed 412 tests. Each run retained all earlier test names, added three regression suites and passed all 330 pinned pairs without skips. The five builds agreed on both page sets. Debug, sanitizer and viewer-disabled builds also matched all 33,928 track and 1,440 ratio cases. The viewer-disabled build matched 1,920 placements.

### Next rendering priorities

Start with the gradient color hint fixture. It accounts for 51,779 of the 81,928 differing pixels on the older pages, with a peak channel error of 24. Compare interior samples at 1× and 2× separately from tile boundaries. In parallel, check parent and last-child bottom margin collapse against the new sibling controls. Preserve the 330 pinned pairs, 16 focused pages, 29 older pages and 1,920 placements. Keep browser default margins and the PNG dependency decision separate.

## Previous kickoff prompt

> Execute the next three-hour session below, starting from the current srvrBrowser HEAD. Prioritize rendering compatibility. Use one coordinator and all available independent worker slots. Keep commits local. Leave SrvrOS, SrvrUI, dependency pins and accessibility work alone. Preserve existing worktrees and evidence. Report the integrated SHA, measured changes, remaining failures and any detached work. Do not push.

## Completed three-hour session

**First visible result.** In a wrapping column, a square flex item grows from 50px to 100px tall. Its width currently stays at 50px. Make the item and its 100%-wide child both reach 100px while the outer inline flex container stays 50px wide. Keep the [previous interactive card](../tests/test_card_reflow.c) passing through expansion and restoration.

The starting point is `25f2477`. Times below are relative to kickoff. Adjust the final freeze to any new deadline. The December 23 stop time has expired.

### Dispatch immediately

| Owner | First task | Evidence required before integration |
| --- | --- | --- |
| Layout worker | Start with detached test `7e13505`. In [column layout](../src/layout/layout.c), trace measurement in `flex_columns` and final distribution in `place_column`. Recompute affected descendants after growth. Check command ordering, clipping, links and work limits. | The fixture starts with 8 passing controls and 16 failures. Target all 24 checks, including nested percentages, alignment and basis variants. Compare upstream `flex-aspect-ratio-013` and `014` at both densities. Preserve nowrap and fixed-width results. |
| Paint worker | Isolate the 40 × 64px `linear-gradient(to right, red, 25%, blue)` in [gradient sampling](../src/srvrui/paint.c). Compare the CSS interpolation rule with Chrome's output before changing the math. | The eight hint samples differ on 51,779 pixels, including 22,884 with a channel error above one level. Compare both counts, the worst error and endpoint controls at 1× and 2×. Preserve existing [analytic sampling tests](../tests/test_conic_gradient.c) and tile boundaries. Keep a standards-correct result if a browser difference is only an approximation. |
| CSS and forms worker | Use detached test `5dcc0e2`. Share validity computation between [forms](../src/core/events.c) and [selector matching](../src/css/css.c). Check required fields, disabled and readonly controls, form ownership and group rules. | Start with two passing controls and nine failing modes. Demonstrate a required unchecked checkbox turning its enclosing card red through `:has(> input:invalid)`. Verify proposed, cancelled and committed states, plus text and select edits. |
| Coordinator | Own shared headers, CMake, integration and evidence. Agree on the validity API before changing [view transactions](../src/core/view.c) and [text edits](../src/core/field.c). Prepare a trusted-host test while other workers reproduce failures. | Event callbacks must see the proposed state. Cancellation or a failed restyle must restore the old value, selection, pixels and hit targets. Keep unfinished selector support detached if the live update path is incomplete. |

### Schedule and additional work

| Elapsed | Checkpoint |
| --- | --- |
| 0–15 min | Check HEAD, disk space and worker capacity. Reproduce the failures in isolated checkouts. The previous Mac run left about 4 GiB free. Reuse suitable private builds and keep the large builds sequential. Check the relevant specification sections and capture browser controls before editing. |
| 15–90 min | Work the four assignments above in parallel. Review small patches as they arrive. Run focused Debug and sanitizer tests, then retest the interactive card on the combined revision. |
| 90–150 min | Finish end-to-end cases and refill free slots from the queue below. Recheck previously passing pages after each layout or paint change. Keep speculative changes separate from the integration branch. |
| 150–180 min | Freeze one candidate, run the matrix and clean export, and leave time for one repair and retest. Record what landed and what remains detached. |

If more slots open, dispatch these independently in order.

1. **Rendering comparisons.** Replay the 29 local pages at both densities. Start from 43 exact matches in 58 frames, with 81,928 differing pixels. Preserve the per-page results so aggregate improvements cannot hide regressions. The previous local evidence is under `build/parallel.HjJil8/`, including `final-report.md`, `rendering.html` and `25f2477/replay.py`. Point the replay at a renderer linked to the new candidate.
2. **JavaScript and DOM.** Extend [dataset reads](../tests/test_script_dataset.c) to computed keys such as `element.dataset[key]`. Let a trusted script choose a class and verify the painted change after flush. Test missing and Unicode keys, protected property names, cancellation, retired realms and rejected writes. Keep ordinary viewer scripts inert.
3. **Browser defaults.** Compare [Framing the hills](../examples/site/framing.html) at 320, 550 and 800px. The 320px image is 284px wide here and 188px in Chrome. Explicit body and figure margins isolate the difference. Audit fixtures that depend on the [zero-margin contract](first-page.md) before proposing a global default change. Coordinate any shared CSS edits with the forms worker.
4. **Local images.** Use detached test `1c3c8c8` to evaluate a portable PNG path, including resource bounds and preservation of BMP behavior. Record any required dependency decision before implementation. Keep this off the critical path.

### Final checks

Preserve all 301 pinned static WPT pairs at 1× and 2×. Count newly verified upstream pairs separately from local tests and browser comparisons. Recheck the 1,920 grid geometries after layout changes. If script behavior changes, repeat the Node comparisons and cancellation tests. Compare test names against the five Mac baselines of 388 Debug, 388 sanitizer, 385 atlas, 353 viewer-disabled and 397 XPC desktop checks. The clean portable export passed 353 tests and standalone Release passed 35. Record failures, skipped checks and any change in test counts.

## Completed December 23 session

The original card goal and numbered assignments below are historical context. Reuse the checkout and review procedures. The next-session targets and baselines above supersede the older ones.

## First outcome

A local page with a two-column card should grow to fit its spanning content, then widen when a trusted script changes an escaped class. The same saved DOM token list should reflect the change. This exercises layout, selector matching, JavaScript bindings, invalidation and SrvrUI paint in one visible result. Each of the first three workers can reproduce a separate failure before anyone merges.

The planning run used `340a62d` on Mac and Chrome for Testing 159.0.8154.6. Recheck the failures at the new base before editing. All dimensions below are CSS pixels at a 320px viewport. Pairs give the width of the card and its green bar.

| Check | Observed in srvrBrowser | Target from Chrome |
| --- | --- | --- |
| Initial layout | 108, 168 | 168, 168 |
| After widening and committing the update | 108, 168 | 208, 208 |
| Same update with plain `wide` in both CSS and JS | 108, 208 | 208, 208 |
| Saved `list.item(1)` after widening | `card:wide` | `card:wide` |
| Saved `list[1]` after widening | `SB_SCRIPT_TYPE` | `card:wide` |

The plain-class control isolates selector matching. The 108px card is the sum of the two nonspanning items and one gap. The green child can already paint beyond it, so measuring only green pixels will miss the grid bug.

```html
<!doctype html>
<style>
body{margin:0}
.card{display:grid;width:max-content;grid-template-columns:auto auto;grid-template-rows:16px 16px;column-gap:8px;background:#eeeeee}
.a{width:40px;grid-row:1;grid-column:1}
.b{width:60px;grid-row:1;grid-column:2}
.bar{grid-row:2;grid-column:1 / 3;width:168px;background:green}
.card\:wide .bar{width:208px}
</style>
<div class="card" id="g"><div class="a"></div><div class="b"></div><div class="bar" id="bar"></div></div>
```

```js
let g=document.getElementById('g');
let list=g.classList;
function widen(){g.classList='card card:wide';return list.item(1)==='card:wide';}
function index(){return list[1]==='card:wide';}
```

Use `sb_view_load_html` and `sb_view_layout`, then supply the JS separately to `sb_script_dom_create`. The ordinary viewer ignores page scripts. Measure both fills by element ID. Call `widen` through `sb_script_realm_call`, check the saved list and unchanged committed frame, call `sb_script_dom_flush` and measure again. Call `index` separately after measuring so its current exception cannot hide the earlier results. In Chrome run the JS in the page and read both bounding rectangles before and after `widen()`.

For the permanent regression, add a restore action and check 168 → 208 → 168. At 100% zoom sample the gray row at (190, 8) and the green row at (190, 24). Both points should enter the card on expansion and leave on restore. Add a linked bar variant for hit testing, keeping the original geometry control. Check the appropriate scaled coordinates at 200% zoom and compare reference paint at 1× and 2× density. Record zoom and density separately.

## Scale by available workers

Count workers **after** reserving the coordinator. This planning session exposed four active slots total, enough for three workers. Worktrees isolate changes. They do not add execution slots. Check the runtime again at kickoff. Start the first N ready assignments for intermediate capacities.

| Workers | Immediate dispatch | How to keep throughput up |
| --- | --- | --- |
| 3 | 1–3 | Coordinator writes the joint test and runs reference comparisons while the three fixes develop. Refill with 5, 8 and 11 as owners free up. |
| 6 | 1–6 | 4 owns the joint test. 5 and 6 investigate independent parser and image cases. Coordinator reviews and integrates. |
| 9 | 1–9 | 7–9 start with independent fixtures and isolated functions. Owners 1 and 2 review any shared integration points. |
| 12 | 1–12 | 10 starts with geometry evidence. 11 supplies upstream cases. 12 runs cross-build checks on immutable candidate commits. |
| 12+ | Add one worker per distinct open question below | Hand out separate reference families, regression review or reproduction tasks. Stop expanding when there is no independent deliverable. |

Every worker starts from the recorded base, reads the relevant section of the [implementation plan](implementation-plan.md), checks the applicable primary spec and existing tests, and returns a failing example or a passing control before broadening scope. For assignments 5–10, the candidate gap must be confirmed on the current branch. If a probe already passes, report it and take the next ready task. Avoid speculative implementation.

## Assignment cards

Copy the corresponding row and the handback contract to each worker. Paths are relative to `srvrBrowser/`. Test names in the ownership column are proposed new files under `tests/`. Each worker owns their own test file.

| ID | Owner and scope | First deliverable and boundaries |
| --- | --- | --- |
| 1 | Grid track sizing · `src/layout/layout.c` grid functions · `test_grid_span_contribution.c` | Inspect `grid_column_bases`, `grid_intrinsic_width` and `grid_tracks`. Cover two content-sized auto columns with one explicit span. Set the bar statically to 168 and 208 separately. Count the gap once. Check individual track positions, reversed source order, a smaller span and existing fixed or capped tracks. Leave general auto placement separate. |
| 2 | CSS identifiers · `src/css/css.c` selector scanner and parser · `test_selector_escape.c` | Match a static `class="card card:wide"` using the escaped selector. Check class and ID escapes, hex termination, invalid trailing escapes and adjacent rules. Exercise stylesheet matching and supported DOM selector calls through the shared parser. Keep declaration parsing separate. |
| 3 | Live DOM token list · `src/script/object.c`, `src/script/program.h` and relevant `src/dom/document.c` methods · `test_class_list_index.c` | Implement bounded indexed reads on saved class lists through `js_read_computed`. Reuse token lookup. Check pending, flushed and restored values, numeric and canonical string keys, out-of-range `undefined` versus `item()` returning `null`. Preserve existing unsupported host and write behavior. Use [the pinned classList cases](../third_party/wpt/dom/nodes/Element-classlist.html) and [item adapter](../tests/test_wpt_class_item.c). |
| 4 | Joint regression and reference · `test_card_reflow.c` | Implement the fixture above using the [grid paint test](../tests/test_grid_fixed_paint.c) as a model. Capture baseline and independent controls immediately. Give the coordinator the test patch early. Register permanently once the combined behavior passes. |
| 5 | HTML tree construction · `src/html/html.c` · `test_html_button_scope.c` | Compare nested button start tags, intervening inline elements and adjacent siblings against a browser DOM tree. If divergent, implement only the supported in-scope close behavior. Check text order, parentage and a valid sibling control. |
| 6 | Local images · `src/core/site.c` and a separate decoder file if warranted · `test_png_local.c` | Establish the portable decoder options already available and compare an opaque local PNG with an equivalent BMP. Check intrinsic size, paint, invalid data and resource limits. Send build/dependency implications to the coordinator first. If a new dependency is necessary, deliver the fixture and decision evidence and move to another ready task. |
| 7 | CSS custom properties · independent declaration fixtures and optional private helper · `test_css_var.c` | Probe one inherited color, a local override, missing-variable fallback and a cycle against browser controls. Agree on the storage and cascade boundary with 2 before wiring it in. Hand shared CSS edits to 2. Defer broad substitution if the prerequisites are missing. |
| 8 | Inline intrinsic sizing · `intrinsic_text_widths` and `fit_auto_width` only · `test_inline_intrinsic.c` | Compare mixed text and nested spans under min-content and max-content widths using deterministic metrics. Check whitespace and a wrapping control. Coordinate helper changes with 1 before landing. |
| 9 | Gradient direction · `src/srvrui/paint.c` · `test_gradient_direction.c` | Compare opposite cardinal directions and equivalent angles by endpoint and midpoint pixels. Separate parsing from paint. Send any `gradient_value` changes to 2 and request shared representation changes from the coordinator. |
| 10 | Absolute containing blocks · positioning functions in `src/layout/layout.c` · `test_absolute_ancestor.c` | Compare a static wrapper inside a positioned grandparent against a positioned wrapper control. Include padding, percentage offsets and linked hit regions. Start with tests. Agree on disjoint functions with 1 and 8 before editing. |
| 11 | Independent WPT evidence · new scoped adapter or manifest proposal | Find a relevant case in the pinned corpus for the earliest fix, check the reference and prove a deliberate mutation fails. Send exact paths and registration to the coordinator. Separate unchanged reftests, extracted assertions and local regressions in counts. |
| 12 | Integration verification · private build and log directories only | Reproduce the baseline, then run the matrix on a named candidate SHA. Report failure logs and the smallest isolated reproducer to the owning worker. Do not change product code or rerun every configuration on every patch. |

**Extra slots.** Assign 13 to a second independent span family with zero gaps, larger gaps and odd widths. Assign 14 to a selector corpus covering punctuation and escaped delimiters in selector lists. Assign 15 to compare an existing local example at narrow and wide viewports, returning the largest reproducible layout mismatch. Assign 16 to review saved DOM handles through failed updates and reloads. Each returns a distinct minimized case, a comparator and a suggested owner. Retire duplicate work immediately.

**Next JS assignment after 3.** Reproduce two independent element changes in one trusted script and flush. Trace `dom_binding.target`, `sb_document_update` in `src/core/view.c`, pending lookups in CSS and document bindings. Agree on the atomic update contract with the coordinator before editing shared state. Verify both elements commit together and a failed update leaves the previous frame intact. This can begin as a read-only probe while other changes land.

## Keep merges off the critical path

1. Record the base SHA, working tree status, free space, available slots and session deadline if supplied. Preserve unrelated changes. Start 1–3 immediately. Assign 4 to the coordinator if needed. Start the remaining independent probes without waiting for the first build.
2. Give each worker a separate checkout, private build directory and evidence directory. The coordinator owns shared `CMakeLists.txt`, `src/core/internal.h`, consolidated test files, documentation and the integration branch. Prefer separate new tests over concurrent edits to `tests/test_css.c` or `tests/test_wpt_baseline.c`. In the 30 commits through `340a62d`, 29 touched CMake, 27 touched layout and 26 touched CSS.
3. As soon as a worker has baseline evidence, queue their reference run while they implement. Workers may register tests in their private CMake copy. Supply registration snippets separately and omit private CMake edits from the lane commit. Keep experimental failures off the integration branch.
4. Review each diff and its baseline failure. Apply a reviewed worker commit to a clean integration checkout with `git cherry-pick -n <sha>`, add its registration and retest before committing. For overlapping changes, return the specific conflict to the relevant owner for a revision on the latest integrated base. Recheck the combined card after each relevant merge. Keep the expected first failures visible until all three land.
5. Refill a freed slot immediately with the highest-priority unblocked assignment. If multiple patches await review, use spare workers for independent review, reproductions or comparisons until the queue clears. Keep one final integration owner. With a shared checkout and no isolation, allow only one editor per file and serialize builds against that checkout.
6. Reserve enough time for a final matrix and one repair cycle. On this machine allow roughly ten minutes initially and adjust from actual runs. Freeze the candidate SHA while final checks run. Workers can prepare further patches separately. Any change to the candidate requires renewed relevant checks.

### Lightweight setup on this Mac

Run from the repository root. Create `run` once, then use a unique lane name per assignment. Give workers the absolute checkout path and require them to run commands from there. Never copy another checkout's CMake cache.

```sh
root=$(git rev-parse --show-toplevel)
base=$(git -C "$root" rev-parse HEAD)
git -C "$root" status --short --branch
df -h "$root"
mkdir -p "$root/build"
run=$(mktemp -d "$root/build/parallel.XXXXXX")
lane="$run/grid"
git -C "$root" worktree add --detach "$lane" "$base"
b="$lane/build-worker"
cmake -S "$lane" -B "$b" -DCMAKE_BUILD_TYPE=Debug \
  -DBUILD_TESTING=ON -DSB_BUILD_VIEWER=OFF -DSB_ENABLE_CORETEXT=OFF \
  -DCMAKE_PREFIX_PATH="$root/build/deps/core-install"
cmake --build "$b" --parallel 2 --target test_grid_cap_paint test_css \
  test_script_class_list test_script_selectors test_wpt_class_item \
  test_grid_explicit test_wpt_baseline
ctest --test-dir "$b" --no-tests=error --output-on-failure -j2 \
  -R '^(grid_cap_paint|css|script_class_list|script_selectors|wpt_class_item|grid_explicit|wpt_baseline)$'
```

All seven checks passed on both a fresh Git export and a detached worktree of the baseline. The worktree run took about nine seconds including setup and compilation. It used about 29 MiB including sources and reused the existing core installation read-only. Confirm that installation exists on the next host. Use the [repository build instructions](../README.md) if it needs provisioning. The sample exercises the portable core. Use the appropriate viewer build for SrvrUI paint, and avoid `SB_SCRIPT_ONLY` for DOM tests.

Build only the targets required by each worker, including their new tests. On the observed 10-CPU, 32 GiB Mac, start with two or three concurrent narrow builds at two jobs each. Run one large build or matrix at a time, reserving a single GUI runner. Give browser comparisons distinct profiles and output directories. Check space before large builds. The planning run had about 17 GiB free and the existing `build/` already occupied about 5.4 GiB. Preserve existing caches, logs and user work. Remove only session-owned worktrees after all changes and evidence are accounted for.

### Worker handback

Send a short message as soon as evidence is ready. Include the assignment ID, base and patch SHA, owned paths, relevant spec section, reduced input, expected and observed output, exact commands and results, shared registration or dependency requests, and remaining limitations. For blocked work, name the missing dependency and the next independent task. Keep the coordinator's live queue to one row per assignment with owner, base, state, evidence and next action.

## Acceptance and reporting

- **First checkpoint** — All three isolated failures pass against the same integrated revision. The joint page widens and restores with correct dimensions, pixels and hit regions. Show a static local version in the Mac viewer and run the mutation through the trusted host test. Preserve the plain-selector control.
- **Regression evidence** — Compare the same build configurations against their own baselines. The last recorded counts were 255 Debug, 255 ASan/UBSan, 252 atlas, 220 core and 264 XPC desktop, totaling 1,246 test executions across configurations. Include new registrations, check for unexpected drops and verify a clean source export. Record unavailable configurations and outstanding failures explicitly.
- **Compatibility evidence** — Preserve the existing 205 static WPT pairs at both densities. Report newly passing upstream cases separately from custom tests and browser comparisons. Show the before/after failure count for each named corpus. These counts do not establish a percentage of web standards implemented.
- **Handoff** — Give the integrated SHA, working tree status, landed patches, outstanding worker branches or detached SHAs, reproducible failures and next unblocked work. Record any skipped manual checks. Keep additional candidate features out of completion claims until verified together.
