#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_moderator_internal.h>
#include <cbuf.h>

Moderator moderator_new(void)
{
    Moderator new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return moderator_init(new);
}

void moderator_free(Moderator p)
{
    free(p);
}

uint32_t moderator_size(void)
{
    return sizeof (struct moderator_tag);
}

Moderator moderator_init(void *mem)
{
    assert(mem != NULL);

    Moderator p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t moderator_size_t(Moderator p)
{
    assert(p != NULL);
    return sizeof *p;
}

void moderator_set_created(Moderator p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp moderator_created(Moderator p)
{
    assert(p != NULL);
    return p->created;
}

void moderator_set_permissions(Moderator p, uint32_t val)
{
    assert(p != NULL);
    p->permissions = val;
}

uint32_t moderator_permissions(Moderator p)
{
    assert(p != NULL);
    return p->permissions;
}

status_t moderator_write(Moderator p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_uint32(conn, p->permissions)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t moderator_recv(Moderator p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_uint32(conn, &p->permissions)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
