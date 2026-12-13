#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_saved_post_internal.h>
#include <cbuf.h>

SavedPost saved_post_new(void)
{
    SavedPost new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return saved_post_init(new);
}

void saved_post_free(SavedPost p)
{
    free(p);
}

uint32_t saved_post_size(void)
{
    return sizeof (struct saved_post_tag);
}

SavedPost saved_post_init(void *mem)
{
    assert(mem != NULL);

    SavedPost p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t saved_post_size_t(SavedPost p)
{
    assert(p != NULL);
    return sizeof *p;
}

void saved_post_set_created(SavedPost p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp saved_post_created(SavedPost p)
{
    assert(p != NULL);
    return p->created;
}

status_t saved_post_write(SavedPost p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t saved_post_recv(SavedPost p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
