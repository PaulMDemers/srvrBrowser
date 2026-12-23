#ifndef SB_LOCAL_DEFERRED_H
#define SB_LOCAL_DEFERRED_H
#include <srvr_browser/script_dom.h>

/* Test host for trusted local fixtures. Borrow the root descriptor for this
 * call. Supply a canonical decoded root-relative entry and a positive width.
 * The static page commits before the scripts are read. Failure after commit
 * leaves that page readable unless the host itself replaces or destroys it.
 * Success returns a caller-owned realm after all scripts and one flush.
 * The result reports undefined, total steps and peak across all entries.
 * Options, cancellation context and result ownership follow script.h. */
sb_script_status sb_script_local_load(sb_view *view, int root_fd, const char *entry, int width,
                                      const sb_script_options *options, sb_script_realm **out,
                                      sb_script_result *result);
#endif
