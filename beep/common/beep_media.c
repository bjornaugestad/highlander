#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_media_internal.h>
#include <cbuf.h>

Media media_new(void)
{
    Media new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return media_init(new);
}

void media_free(Media p)
{
    free(p);
}

uint32_t media_size(void)
{
    return sizeof (struct media_tag);
}

Media media_init(void *mem)
{
    assert(mem != NULL);

    Media p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t media_size_t(Media p)
{
    assert(p != NULL);
    return sizeof *p;
}

void media_set_id(Media p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t media_id(Media p)
{
    assert(p != NULL);
    return p->id;
}

void media_set_content_id(Media p, dbid_t val)
{
    assert(p != NULL);
    p->content_id = val;
}

dbid_t media_content_id(Media p)
{
    assert(p != NULL);
    return p->content_id;
}

void media_set_user_id(Media p, dbid_t val)
{
    assert(p != NULL);
    p->user_id = val;
}

dbid_t media_user_id(Media p)
{
    assert(p != NULL);
    return p->user_id;
}

void media_set_created(Media p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp media_created(Media p)
{
    assert(p != NULL);
    return p->created;
}

void media_set_references(Media p, uint64_t val)
{
    assert(p != NULL);
    p->references = val;
}

uint64_t media_references(Media p)
{
    assert(p != NULL);
    return p->references;
}

void media_set_flags(Media p, uint32_t val)
{
    assert(p != NULL);
    p->flags = val;
}

uint32_t media_flags(Media p)
{
    assert(p != NULL);
    return p->flags;
}

void media_set_filename(Media p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->filename);
    memcpy(p->filename, val, len + 1);
}

const char *media_filename(Media p)
{
    assert(p != NULL);
    return p->filename;
}

status_t media_write(Media p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->content_id)
    ||  !writebuf_int64(conn, p->user_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_uint64(conn, p->references)
    ||  !writebuf_uint32(conn, p->flags)
    ||  !writebuf_string(conn, p->filename)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t media_recv(Media p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->content_id)
    ||  !readbuf_int64(conn, &p->user_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_uint64(conn, &p->references)
    ||  !readbuf_uint32(conn, &p->flags)
    ||  !readbuf_string(conn, p->filename, sizeof p->filename)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
