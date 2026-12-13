#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_subscriber_internal.h>
#include <cbuf.h>

Subscriber subscriber_new(void)
{
    Subscriber new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return subscriber_init(new);
}

void subscriber_free(Subscriber p)
{
    free(p);
}

uint32_t subscriber_size(void)
{
    return sizeof (struct subscriber_tag);
}

Subscriber subscriber_init(void *mem)
{
    assert(mem != NULL);

    Subscriber p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t subscriber_size_t(Subscriber p)
{
    assert(p != NULL);
    return sizeof *p;
}

void subscriber_set_created(Subscriber p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp subscriber_created(Subscriber p)
{
    assert(p != NULL);
    return p->created;
}

status_t subscriber_write(Subscriber p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t subscriber_recv(Subscriber p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
