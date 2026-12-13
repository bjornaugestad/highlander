#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_post_media_internal.h>
#include <cbuf.h>

PostMedia post_media_new(void)
{
    PostMedia new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return post_media_init(new);
}

void post_media_free(PostMedia p)
{
    free(p);
}

uint32_t post_media_size(void)
{
    return sizeof (struct post_media_tag);
}

PostMedia post_media_init(void *mem)
{
    assert(mem != NULL);

    PostMedia p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t post_media_size_t(PostMedia p)
{
    assert(p != NULL);
    return sizeof *p;
}

void post_media_set_position(PostMedia p, uint32_t val)
{
    assert(p != NULL);
    p->position = val;
}

uint32_t post_media_position(PostMedia p)
{
    assert(p != NULL);
    return p->position;
}

void post_media_set_caption(PostMedia p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->caption);
    memcpy(p->caption, val, len + 1);
}

const char *post_media_caption(PostMedia p)
{
    assert(p != NULL);
    return p->caption;
}

status_t post_media_write(PostMedia p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_uint32(conn, p->position)
    ||  !writebuf_string(conn, p->caption)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t post_media_recv(PostMedia p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_uint32(conn, &p->position)
    ||  !readbuf_string(conn, p->caption, sizeof p->caption)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
