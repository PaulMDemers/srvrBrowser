#ifndef SB_RENDERER_XPC_TEST_IDS_H
#define SB_RENDERER_XPC_TEST_IDS_H

#include <stdint.h>

/* Only services built with RENDER_TEST_MARKER reserve these request IDs.
 * Preview applications render these as ordinary page requests. */
#define RENDER_TEST_DELAY      UINT32_MAX
#define RENDER_TEST_DISCONNECT (UINT32_MAX - 1)
#define RENDER_TEST_STALL      (UINT32_MAX - 2)
#define RENDER_TEST_GATE       (UINT32_MAX - 3)
#define RENDER_TEST_STATUS     (UINT32_MAX - 4)
#define RENDER_TEST_RELEASE    (UINT32_MAX - 5)
#define RENDER_TEST_PAINT_GATE (UINT32_MAX - 6)

#endif
