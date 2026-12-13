#ifndef BEEP_SUB_H
#define BEEP_SUB_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sub_tag *Sub;

Sub sub_new(void);
void sub_free(Sub p);
uint32_t sub_size(void);
Sub sub_init(void *mem);
size_t sub_size_t(Sub p);

// Setters
void sub_set_id(Sub p, dbid_t val);
void sub_set_creator_id(Sub p, dbid_t val);
void sub_set_created(Sub p, timestamp val);
void sub_set_flags(Sub p, uint32_t val);
void sub_set_name(Sub p, const char *val);
void sub_set_title(Sub p, const char *val);
void sub_set_description(Sub p, const char *val);

// Getters
dbid_t sub_id(Sub p);
dbid_t sub_creator_id(Sub p);
timestamp sub_created(Sub p);
uint32_t sub_flags(Sub p);
const char *sub_name(Sub p);
const char *sub_title(Sub p);
const char *sub_description(Sub p);

// Record serialization without request header or flush.
status_t sub_write(Sub p, connection conn);
status_t sub_recv(Sub p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
