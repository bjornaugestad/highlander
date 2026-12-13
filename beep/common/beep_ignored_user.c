#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_ignored_user_internal.h>
#include <cbuf.h>

IgnoredUser ignored_user_new(void)
{
    IgnoredUser new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return ignored_user_init(new);
}

void ignored_user_free(IgnoredUser p)
{
    free(p);
}

uint32_t ignored_user_size(void)
{
    return sizeof (struct ignored_user_tag);
}

IgnoredUser ignored_user_init(void *mem)
{
    assert(mem != NULL);

    IgnoredUser p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t ignored_user_size_t(IgnoredUser p)
{
    assert(p != NULL);
    return sizeof *p;
}

void ignored_user_set_created(IgnoredUser p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp ignored_user_created(IgnoredUser p)
{
    assert(p != NULL);
    return p->created;
}

void ignored_user_set_expires(IgnoredUser p, timestamp val)
{
    assert(p != NULL);
    p->expires = val;
}

timestamp ignored_user_expires(IgnoredUser p)
{
    assert(p != NULL);
    return p->expires;
}

void ignored_user_set_flags(IgnoredUser p, uint64_t val)
{
    assert(p != NULL);
    p->flags = val;
}

uint64_t ignored_user_flags(IgnoredUser p)
{
    assert(p != NULL);
    return p->flags;
}

status_t ignored_user_write(IgnoredUser p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int64(conn, p->expires)
    ||  !writebuf_uint64(conn, p->flags)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t ignored_user_recv(IgnoredUser p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int64(conn, &p->expires)
    ||  !readbuf_uint64(conn, &p->flags)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
