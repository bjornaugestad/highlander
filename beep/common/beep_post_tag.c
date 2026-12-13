#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_post_tag_internal.h>
#include <cbuf.h>

PostTag post_tag_new(void)
{
    PostTag new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return post_tag_init(new);
}

void post_tag_free(PostTag p)
{
    free(p);
}

uint32_t post_tag_size(void)
{
    return sizeof (struct post_tag_tag);
}

PostTag post_tag_init(void *mem)
{
    assert(mem != NULL);

    PostTag p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t post_tag_size_t(PostTag p)
{
    assert(p != NULL);
    return sizeof *p;
}

void post_tag_set_created(PostTag p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp post_tag_created(PostTag p)
{
    assert(p != NULL);
    return p->created;
}

status_t post_tag_write(PostTag p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t post_tag_recv(PostTag p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
