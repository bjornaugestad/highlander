#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_sub_internal.h>
#include <cbuf.h>

Sub sub_new(void)
{
    Sub new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return sub_init(new);
}

void sub_free(Sub p)
{
    free(p);
}

uint32_t sub_size(void)
{
    return sizeof (struct sub_tag);
}

Sub sub_init(void *mem)
{
    assert(mem != NULL);

    Sub p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t sub_size_t(Sub p)
{
    assert(p != NULL);
    return sizeof *p;
}

void sub_set_id(Sub p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t sub_id(Sub p)
{
    assert(p != NULL);
    return p->id;
}

void sub_set_creator_id(Sub p, dbid_t val)
{
    assert(p != NULL);
    p->creator_id = val;
}

dbid_t sub_creator_id(Sub p)
{
    assert(p != NULL);
    return p->creator_id;
}

void sub_set_created(Sub p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp sub_created(Sub p)
{
    assert(p != NULL);
    return p->created;
}

void sub_set_flags(Sub p, uint32_t val)
{
    assert(p != NULL);
    p->flags = val;
}

uint32_t sub_flags(Sub p)
{
    assert(p != NULL);
    return p->flags;
}

void sub_set_name(Sub p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->name);
    memcpy(p->name, val, n + 1);
}

const char *sub_name(Sub p)
{
    assert(p != NULL);
    return p->name;
}

void sub_set_title(Sub p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->title);
    memcpy(p->title, val, n + 1);
}

const char *sub_title(Sub p)
{
    assert(p != NULL);
    return p->title;
}

void sub_set_description(Sub p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->description);
    memcpy(p->description, val, n + 1);
}

const char *sub_description(Sub p)
{
    assert(p != NULL);
    return p->description;
}

status_t sub_write(Sub p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->creator_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_uint32(conn, p->flags)
    ||  !writebuf_string(conn, p->name)
    ||  !writebuf_string(conn, p->title)
    ||  !writebuf_string(conn, p->description)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t sub_recv(Sub p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->creator_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_uint32(conn, &p->flags)
    ||  !readbuf_string(conn, p->name, sizeof p->name)
    ||  !readbuf_string(conn, p->title, sizeof p->title)
    ||  !readbuf_string(conn, p->description, sizeof p->description)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
