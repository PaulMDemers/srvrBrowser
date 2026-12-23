#ifndef TEST_RENDERER_XPC_ADMISSION_H
#define TEST_RENDERER_XPC_ADMISSION_H

/* The optional callback runs on the caller's thread while both service
 * slots are occupied. All test requests have finished on return. */
void renderer_xpc_admission(void (*while_full)(void *), void *context);

#endif
