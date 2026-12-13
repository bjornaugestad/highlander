#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_comment_media_internal.h>
#include <cbuf.h>

CommentMedia comment_media_new(void)
{
    CommentMedia new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return comment_media_init(new);
}

void comment_media_free(CommentMedia p)
{
    free(p);
}

uint32_t comment_media_size(void)
{
    return sizeof (struct comment_media_tag);
}

CommentMedia comment_media_init(void *mem)
{
    assert(mem != NULL);

    CommentMedia p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t comment_media_size_t(CommentMedia p)
{
    assert(p != NULL);
    return sizeof *p;
}

void comment_media_set_position(CommentMedia p, uint32_t val)
{
    assert(p != NULL);
    p->position = val;
}

uint32_t comment_media_position(CommentMedia p)
{
    assert(p != NULL);
    return p->position;
}

void comment_media_set_caption(CommentMedia p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->caption);
    memcpy(p->caption, val, len + 1);
}

const char *comment_media_caption(CommentMedia p)
{
    assert(p != NULL);
    return p->caption;
}

status_t comment_media_write(CommentMedia p, connection conn)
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

status_t comment_media_recv(CommentMedia p, connection conn)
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
