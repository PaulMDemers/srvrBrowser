#ifndef SRVR_BROWSER_SCRIPT_DOM_H
#define SRVR_BROWSER_SCRIPT_DOM_H
#include <srvr_browser/script.h>
#include <srvr_browser/view.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Experimental test host. Bind explicitly supplied source to the current
 * committed document. This does not load or execute scripts from markup.
 * Use on the view's owner thread. Reflow and failed loads keep the binding.
 * A successful replacement or view destruction invalidates it. The caller
 * must still destroy the realm. Results and options follow script.h. */
sb_script_status sb_script_dom_create(sb_view *view, const char *source, size_t length,
                                      const sb_script_options *options,
                                      sb_script_realm **out, sb_script_result *result);

/* Forward a borrowed at-target click, input, change, invalid or submit event from the
 * view's observer. Registered script functions run in registration order
 * with one shared event argument. Return values are ignored and completion
 * is undefined. This convenience call discards the observer flags.
 * Uncaught exceptions allow later listeners to run and keep staged writes.
 * The first exception is reported unless a terminal error interrupts delivery.
 * All listeners for this call share a single step budget. */
sb_script_status sb_script_dom_dispatch(sb_script_realm *realm, const sb_view *view,
                                        const sb_event *event, sb_script_result *result);

/* Return *flags from the view observer to honor preventDefault(). Both
 * outputs are required. Cancellation of a cancelable event survives a
 * later listener error or interruption. Rejected calls return zero flags.
 * Saved events retain target and cancellation state, with currentTarget
 * null after delivery. Submit events also retain the activating button.
 * Later changes cannot alter a completed activation. */
sb_script_status sb_script_dom_dispatch_with_flags(sb_script_realm *realm, const sb_view *view,
                                                   const sb_event *event, unsigned *flags,
                                                   sb_script_result *result);

/* Drain queueMicrotask work after setup or named calls. Event listeners
 * and timer callbacks drain their own queue before returning. Jobs share
 * one step budget and run in insertion order, including nested additions.
 * The host must finish a checkpoint before delivering an event, advancing
 * the clock or publishing pending changes. */
sb_script_status sb_script_dom_checkpoint(sb_script_realm *realm, sb_script_result *result);

/* Advance this realm's monotonic clock (initially zero) outside dispatch.
 * Deliver at most one due timeout, oldest first for equal deadlines.
 * Both outputs are required. *fired is 1 when a timer was consumed, even
 * on callback failure, or 0 if idle or rejected. Returns SB_SCRIPT_INVALID
 * for backward time, a busy document or a retired realm. As with listeners,
 * an uncaught exception is reported without discarding staged writes.
 * Call flush separately when ready to publish. */
sb_script_status sb_script_dom_pump(sb_script_realm *realm, uint64_t now_ms,
                                    int *fired, sb_script_result *result);

/* Advance the monotonic clock without firing a timer. The required output is
 * -1 when idle, 0 when due, or the milliseconds until the next deadline,
 * capped at INT_MAX. Busy, retired, backward-time and pending-job calls are
 * rejected without changing the clock or consuming pending work. */
sb_script_status sb_script_dom_clock(sb_script_realm *realm, uint64_t now_ms, int *wait_ms);

/* Stage changes on up to 32 distinct elements. p, div and span support
 * class and text updates. Anchors support class updates only.
 * Class changes work on containers and empty elements. A 33rd target
 * returns SB_SCRIPT_LIMIT and drops all staged changes. The live classList
 * accepts string tokens. Empty tokens in add/remove raise SyntaxError.
 * ASCII whitespace in those tokens raises InvalidCharacterError.
 * textContent writes require an original sole text child. It can
 * be refilled after an empty replacement. Both exclude button and select/option
 * subtrees. Reads in the writing realm see all staged values. Other realms
 * see committed values. A failed named call or interrupted delivery
 * discards the entire pending batch.
 * JS bindings keep their values.
 * Call after event dispatch to publish the batch and refresh the layout.
 * A busy view or realm returns SB_SCRIPT_INVALID without consuming the batch.
 * A failed rebuild returns SB_SCRIPT_LIMIT and discards the batch, preserving
 * the previous document and layout. An empty flush succeeds on an idle binding. */
sb_script_status sb_script_dom_flush(sb_script_realm *realm);

#ifdef __cplusplus
}
#endif
#endif
