#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_comment_moderation_internal.h>
#include <cbuf.h>

CommentModeration comment_moderation_new(void)
{
    CommentModeration new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return comment_moderation_init(new);
}

void comment_moderation_free(CommentModeration p)
{
    free(p);
}

uint32_t comment_moderation_size(void)
{
    return sizeof (struct comment_moderation_tag);
}

CommentModeration comment_moderation_init(void *mem)
{
    assert(mem != NULL);

    CommentModeration p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t comment_moderation_size_t(CommentModeration p)
{
    assert(p != NULL);
    return sizeof *p;
}

void comment_moderation_set_id(CommentModeration p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t comment_moderation_id(CommentModeration p)
{
    assert(p != NULL);
    return p->id;
}

void comment_moderation_set_comment_id(CommentModeration p, dbid_t val)
{
    assert(p != NULL);
    p->comment_id = val;
}

dbid_t comment_moderation_comment_id(CommentModeration p)
{
    assert(p != NULL);
    return p->comment_id;
}

void comment_moderation_set_moderator_id(CommentModeration p, dbid_t val)
{
    assert(p != NULL);
    p->moderator_id = val;
}

dbid_t comment_moderation_moderator_id(CommentModeration p)
{
    assert(p != NULL);
    return p->moderator_id;
}

void comment_moderation_set_created(CommentModeration p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp comment_moderation_created(CommentModeration p)
{
    assert(p != NULL);
    return p->created;
}

void comment_moderation_set_fair(CommentModeration p, uint64_t val)
{
    assert(p != NULL);
    p->fair = val;
}

uint64_t comment_moderation_fair(CommentModeration p)
{
    assert(p != NULL);
    return p->fair;
}

void comment_moderation_set_unfair(CommentModeration p, uint64_t val)
{
    assert(p != NULL);
    p->unfair = val;
}

uint64_t comment_moderation_unfair(CommentModeration p)
{
    assert(p != NULL);
    return p->unfair;
}

void comment_moderation_set_score(CommentModeration p, int32_t val)
{
    assert(p != NULL);
    p->score = val;
}

int32_t comment_moderation_score(CommentModeration p)
{
    assert(p != NULL);
    return p->score;
}

void comment_moderation_set_reason(CommentModeration p, uint32_t val)
{
    assert(p != NULL);
    p->reason = val;
}

uint32_t comment_moderation_reason(CommentModeration p)
{
    assert(p != NULL);
    return p->reason;
}

status_t comment_moderation_write(CommentModeration p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->comment_id)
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

status_t comment_moderation_recv(CommentModeration p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->comment_id)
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
