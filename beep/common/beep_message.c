#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_message_internal.h>
#include <cbuf.h>

Message message_new(void)
{
    Message new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return message_init(new);
}

void message_free(Message p)
{
    free(p);
}

uint32_t message_size(void)
{
    return sizeof (struct message_tag);
}

Message message_init(void *mem)
{
    assert(mem != NULL);

    Message p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t message_size_t(Message p)
{
    assert(p != NULL);
    return sizeof *p;
}

void message_set_id(Message p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t message_id(Message p)
{
    assert(p != NULL);
    return p->id;
}

void message_set_sender_id(Message p, dbid_t val)
{
    assert(p != NULL);
    p->sender_id = val;
}

dbid_t message_sender_id(Message p)
{
    assert(p != NULL);
    return p->sender_id;
}

void message_set_recipient_id(Message p, dbid_t val)
{
    assert(p != NULL);
    p->recipient_id = val;
}

dbid_t message_recipient_id(Message p)
{
    assert(p != NULL);
    return p->recipient_id;
}

void message_set_parent_id(Message p, dbid_t val)
{
    assert(p != NULL);
    p->parent_id = val;
}

dbid_t message_parent_id(Message p)
{
    assert(p != NULL);
    return p->parent_id;
}

void message_set_created(Message p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp message_created(Message p)
{
    assert(p != NULL);
    return p->created;
}

void message_set_read(Message p, timestamp val)
{
    assert(p != NULL);
    p->read = val;
}

timestamp message_read(Message p)
{
    assert(p != NULL);
    return p->read;
}

void message_set_flags(Message p, uint64_t val)
{
    assert(p != NULL);
    p->flags = val;
}

uint64_t message_flags(Message p)
{
    assert(p != NULL);
    return p->flags;
}

void message_set_subject(Message p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->subject);
    memcpy(p->subject, val, n + 1);
}

const char *message_subject(Message p)
{
    assert(p != NULL);
    return p->subject;
}

void message_set_text(Message p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->text);
    memcpy(p->text, val, n + 1);
}

const char *message_text(Message p)
{
    assert(p != NULL);
    return p->text;
}

status_t message_write(Message p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->sender_id)
    ||  !writebuf_int64(conn, p->recipient_id)
    ||  !writebuf_int64(conn, p->parent_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int64(conn, p->read)
    ||  !writebuf_uint64(conn, p->flags)
    ||  !writebuf_string(conn, p->subject)
    ||  !writebuf_string(conn, p->text)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t message_recv(Message p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->sender_id)
    ||  !readbuf_int64(conn, &p->recipient_id)
    ||  !readbuf_int64(conn, &p->parent_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int64(conn, &p->read)
    ||  !readbuf_uint64(conn, &p->flags)
    ||  !readbuf_string(conn, p->subject, sizeof p->subject)
    ||  !readbuf_string(conn, p->text, sizeof p->text)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
