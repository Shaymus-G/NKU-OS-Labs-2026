#ifndef __KERN_SYNC_CHECK_SYNC_H__
#define __KERN_SYNC_CHECK_SYNC_H__

/* Call from init's thread context, with scheduling and timer IRQs available. */
void check_sync(void);

#endif
