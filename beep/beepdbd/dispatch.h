#ifndef BEEP_DISPATCH_H
#define BEEP_DISPATCH_H

#include <stdint.h>

void *beep_callback(void *arg);
uint16_t reply_status(int cause);

#endif
