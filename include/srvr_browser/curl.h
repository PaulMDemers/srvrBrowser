#ifndef SRVR_BROWSER_CURL_H
#define SRVR_BROWSER_CURL_H

#include <srvr_browser/site.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sb_curl sb_curl;
/* The caller initializes libcurl globally before creating the adapter and
 * cleans it up after destruction. The loopback site is borrowed and must
 * outlive the adapter. The adapter exclusively owns request dispatch and the
 * site's cancel handler until destruction. Destruction cancels the site's
 * pending navigation. ca_file may be NULL to use libcurl's platform trust store.
 * timeout_ms must be nonzero. All calls run on the site's owner thread. */
sb_curl *sb_curl_create(sb_site *site, const char *ca_file, unsigned timeout_ms);
void sb_curl_destroy(sb_curl *adapter);
/* Advance without waiting. Returns 1 while work remains, 0 when idle or
 * committed, and -1 on a failed operation. Call again on later loop ticks. */
int sb_curl_pump(sb_curl *adapter);

#ifdef __cplusplus
}
#endif
#endif
