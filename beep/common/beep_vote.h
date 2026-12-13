#ifndef BEEP_VOTE_H
#define BEEP_VOTE_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vote_tag *Vote;

Vote vote_new(void);
void vote_free(Vote p);
uint32_t vote_size(void);
Vote vote_init(void *mem);
size_t vote_size_t(Vote p);

// Setters
void vote_set_created(Vote p, timestamp val);
void vote_set_upvotes(Vote p, int32_t val);
void vote_set_downvotes(Vote p, int32_t val);

// Getters
timestamp vote_created(Vote p);
int32_t vote_upvotes(Vote p);
int32_t vote_downvotes(Vote p);

// Record serialization without request header or flush.
status_t vote_write(Vote p, connection conn);
status_t vote_recv(Vote p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
