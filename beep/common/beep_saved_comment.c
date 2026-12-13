#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_saved_comment_internal.h>
#include <cbuf.h>

SavedComment saved_comment_new(void)
{
    SavedComment new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return saved_comment_init(new);
}

void saved_comment_free(SavedComment p)
{
    free(p);
}

uint32_t saved_comment_size(void)
{
    return sizeof (struct saved_comment_tag);
}

SavedComment saved_comment_init(void *mem)
{
    assert(mem != NULL);

    SavedComment p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t saved_comment_size_t(SavedComment p)
{
    assert(p != NULL);
    return sizeof *p;
}

void saved_comment_set_created(SavedComment p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp saved_comment_created(SavedComment p)
{
    assert(p != NULL);
    return p->created;
}

status_t saved_comment_write(SavedComment p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t saved_comment_recv(SavedComment p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
