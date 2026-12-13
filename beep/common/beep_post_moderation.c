#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_post_moderation_internal.h>
#include <cbuf.h>

PostModeration post_moderation_new(void)
{
    PostModeration new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return post_moderation_init(new);
}

void post_moderation_free(PostModeration p)
{
    free(p);
}

uint32_t post_moderation_size(void)
{
    return sizeof (struct post_moderation_tag);
}

PostModeration post_moderation_init(void *mem)
{
    assert(mem != NULL);

    PostModeration p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t post_moderation_size_t(PostModeration p)
{
    assert(p != NULL);
    return sizeof *p;
}

void post_moderation_set_id(PostModeration p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t post_moderation_id(PostModeration p)
{
    assert(p != NULL);
    return p->id;
}

void post_moderation_set_post_id(PostModeration p, dbid_t val)
{
    assert(p != NULL);
    p->post_id = val;
}

dbid_t post_moderation_post_id(PostModeration p)
{
    assert(p != NULL);
    return p->post_id;
}

void post_moderation_set_moderator_id(PostModeration p, dbid_t val)
{
    assert(p != NULL);
    p->moderator_id = val;
}

dbid_t post_moderation_moderator_id(PostModeration p)
{
    assert(p != NULL);
    return p->moderator_id;
}

void post_moderation_set_created(PostModeration p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp post_moderation_created(PostModeration p)
{
    assert(p != NULL);
    return p->created;
}

void post_moderation_set_fair(PostModeration p, uint64_t val)
{
    assert(p != NULL);
    p->fair = val;
}

uint64_t post_moderation_fair(PostModeration p)
{
    assert(p != NULL);
    return p->fair;
}

void post_moderation_set_unfair(PostModeration p, uint64_t val)
{
    assert(p != NULL);
    p->unfair = val;
}

uint64_t post_moderation_unfair(PostModeration p)
{
    assert(p != NULL);
    return p->unfair;
}

void post_moderation_set_score(PostModeration p, int32_t val)
{
    assert(p != NULL);
    p->score = val;
}

int32_t post_moderation_score(PostModeration p)
{
    assert(p != NULL);
    return p->score;
}

void post_moderation_set_reason(PostModeration p, uint32_t val)
{
    assert(p != NULL);
    p->reason = val;
}

uint32_t post_moderation_reason(PostModeration p)
{
    assert(p != NULL);
    return p->reason;
}

status_t post_moderation_write(PostModeration p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->post_id)
    ||  !writebuf_int64(conn, p->moderator_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_uint64(conn, p->fair)
    ||  !writebuf_uint64(conn, p->unfair)
    ||  !writebuf_int32(conn, p->score)
    ||  !writebuf_uint32(conn, p->reason)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t post_moderation_recv(PostModeration p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->post_id)
    ||  !readbuf_int64(conn, &p->moderator_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_uint64(conn, &p->fair)
    ||  !readbuf_uint64(conn, &p->unfair)
    ||  !readbuf_int32(conn, &p->score)
    ||  !readbuf_uint32(conn, &p->reason)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
