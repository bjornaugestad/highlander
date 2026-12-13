#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_notification_internal.h>
#include <cbuf.h>

Notification notification_new(void)
{
    Notification new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return notification_init(new);
}

void notification_free(Notification p)
{
    free(p);
}

uint32_t notification_size(void)
{
    return sizeof (struct notification_tag);
}

Notification notification_init(void *mem)
{
    assert(mem != NULL);

    Notification p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t notification_size_t(Notification p)
{
    assert(p != NULL);
    return sizeof *p;
}

void notification_set_id(Notification p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t notification_id(Notification p)
{
    assert(p != NULL);
    return p->id;
}

void notification_set_user_id(Notification p, dbid_t val)
{
    assert(p != NULL);
    p->user_id = val;
}

dbid_t notification_user_id(Notification p)
{
    assert(p != NULL);
    return p->user_id;
}

void notification_set_actor_id(Notification p, dbid_t val)
{
    assert(p != NULL);
    p->actor_id = val;
}

dbid_t notification_actor_id(Notification p)
{
    assert(p != NULL);
    return p->actor_id;
}

void notification_set_post_id(Notification p, dbid_t val)
{
    assert(p != NULL);
    p->post_id = val;
}

dbid_t notification_post_id(Notification p)
{
    assert(p != NULL);
    return p->post_id;
}

void notification_set_comment_id(Notification p, dbid_t val)
{
    assert(p != NULL);
    p->comment_id = val;
}

dbid_t notification_comment_id(Notification p)
{
    assert(p != NULL);
    return p->comment_id;
}

void notification_set_message_id(Notification p, dbid_t val)
{
    assert(p != NULL);
    p->message_id = val;
}

dbid_t notification_message_id(Notification p)
{
    assert(p != NULL);
    return p->message_id;
}

void notification_set_created(Notification p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp notification_created(Notification p)
{
    assert(p != NULL);
    return p->created;
}

void notification_set_read(Notification p, timestamp val)
{
    assert(p != NULL);
    p->read = val;
}

timestamp notification_read(Notification p)
{
    assert(p != NULL);
    return p->read;
}

void notification_set_type(Notification p, uint32_t val)
{
    assert(p != NULL);
    p->type = val;
}

uint32_t notification_type(Notification p)
{
    assert(p != NULL);
    return p->type;
}

status_t notification_write(Notification p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->user_id)
    ||  !writebuf_int64(conn, p->actor_id)
    ||  !writebuf_int64(conn, p->post_id)
    ||  !writebuf_int64(conn, p->comment_id)
    ||  !writebuf_int64(conn, p->message_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int64(conn, p->read)
    ||  !writebuf_uint32(conn, p->type)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t notification_recv(Notification p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->user_id)
    ||  !readbuf_int64(conn, &p->actor_id)
    ||  !readbuf_int64(conn, &p->post_id)
    ||  !readbuf_int64(conn, &p->comment_id)
    ||  !readbuf_int64(conn, &p->message_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int64(conn, &p->read)
    ||  !readbuf_uint32(conn, &p->type)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
