#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_moderation_log_internal.h>
#include <cbuf.h>

ModerationLog moderation_log_new(void)
{
    ModerationLog new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return moderation_log_init(new);
}

void moderation_log_free(ModerationLog p)
{
    free(p);
}

uint32_t moderation_log_size(void)
{
    return sizeof (struct moderation_log_tag);
}

ModerationLog moderation_log_init(void *mem)
{
    assert(mem != NULL);

    ModerationLog p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t moderation_log_size_t(ModerationLog p)
{
    assert(p != NULL);
    return sizeof *p;
}

void moderation_log_set_id(ModerationLog p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t moderation_log_id(ModerationLog p)
{
    assert(p != NULL);
    return p->id;
}

void moderation_log_set_moderator_id(ModerationLog p, dbid_t val)
{
    assert(p != NULL);
    p->moderator_id = val;
}

dbid_t moderation_log_moderator_id(ModerationLog p)
{
    assert(p != NULL);
    return p->moderator_id;
}

void moderation_log_set_user_id(ModerationLog p, dbid_t val)
{
    assert(p != NULL);
    p->user_id = val;
}

dbid_t moderation_log_user_id(ModerationLog p)
{
    assert(p != NULL);
    return p->user_id;
}

void moderation_log_set_sub_id(ModerationLog p, dbid_t val)
{
    assert(p != NULL);
    p->sub_id = val;
}

dbid_t moderation_log_sub_id(ModerationLog p)
{
    assert(p != NULL);
    return p->sub_id;
}

void moderation_log_set_post_id(ModerationLog p, dbid_t val)
{
    assert(p != NULL);
    p->post_id = val;
}

dbid_t moderation_log_post_id(ModerationLog p)
{
    assert(p != NULL);
    return p->post_id;
}

void moderation_log_set_comment_id(ModerationLog p, dbid_t val)
{
    assert(p != NULL);
    p->comment_id = val;
}

dbid_t moderation_log_comment_id(ModerationLog p)
{
    assert(p != NULL);
    return p->comment_id;
}

void moderation_log_set_created(ModerationLog p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp moderation_log_created(ModerationLog p)
{
    assert(p != NULL);
    return p->created;
}

void moderation_log_set_expires(ModerationLog p, timestamp val)
{
    assert(p != NULL);
    p->expires = val;
}

timestamp moderation_log_expires(ModerationLog p)
{
    assert(p != NULL);
    return p->expires;
}

void moderation_log_set_action(ModerationLog p, uint32_t val)
{
    assert(p != NULL);
    p->action = val;
}

uint32_t moderation_log_action(ModerationLog p)
{
    assert(p != NULL);
    return p->action;
}

void moderation_log_set_reason(ModerationLog p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->reason);
    memcpy(p->reason, val, n + 1);
}

const char *moderation_log_reason(ModerationLog p)
{
    assert(p != NULL);
    return p->reason;
}

status_t moderation_log_write(ModerationLog p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->moderator_id)
    ||  !writebuf_int64(conn, p->user_id)
    ||  !writebuf_int64(conn, p->sub_id)
    ||  !writebuf_int64(conn, p->post_id)
    ||  !writebuf_int64(conn, p->comment_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int64(conn, p->expires)
    ||  !writebuf_uint32(conn, p->action)
    ||  !writebuf_string(conn, p->reason)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t moderation_log_recv(ModerationLog p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->moderator_id)
    ||  !readbuf_int64(conn, &p->user_id)
    ||  !readbuf_int64(conn, &p->sub_id)
    ||  !readbuf_int64(conn, &p->post_id)
    ||  !readbuf_int64(conn, &p->comment_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int64(conn, &p->expires)
    ||  !readbuf_uint32(conn, &p->action)
    ||  !readbuf_string(conn, p->reason, sizeof p->reason)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
