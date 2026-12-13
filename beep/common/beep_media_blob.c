#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_media_blob_internal.h>
#include <cbuf.h>

MediaBlob media_blob_new(void)
{
    MediaBlob new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return media_blob_init(new);
}

void media_blob_free(MediaBlob p)
{
    free(p);
}

uint32_t media_blob_size(void)
{
    return sizeof (struct media_blob_tag);
}

MediaBlob media_blob_init(void *mem)
{
    assert(mem != NULL);

    MediaBlob p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t media_blob_size_t(MediaBlob p)
{
    assert(p != NULL);
    return sizeof *p;
}

void media_blob_set_id(MediaBlob p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t media_blob_id(MediaBlob p)
{
    assert(p != NULL);
    return p->id;
}

void media_blob_set_created(MediaBlob p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp media_blob_created(MediaBlob p)
{
    assert(p != NULL);
    return p->created;
}

void media_blob_set_filesize(MediaBlob p, uint64_t val)
{
    assert(p != NULL);
    p->filesize = val;
}

uint64_t media_blob_filesize(MediaBlob p)
{
    assert(p != NULL);
    return p->filesize;
}

void media_blob_set_references(MediaBlob p, uint64_t val)
{
    assert(p != NULL);
    p->references = val;
}

uint64_t media_blob_references(MediaBlob p)
{
    assert(p != NULL);
    return p->references;
}

void media_blob_set_duration_ms(MediaBlob p, uint64_t val)
{
    assert(p != NULL);
    p->duration_ms = val;
}

uint64_t media_blob_duration_ms(MediaBlob p)
{
    assert(p != NULL);
    return p->duration_ms;
}

void media_blob_set_width(MediaBlob p, uint32_t val)
{
    assert(p != NULL);
    p->width = val;
}

uint32_t media_blob_width(MediaBlob p)
{
    assert(p != NULL);
    return p->width;
}

void media_blob_set_height(MediaBlob p, uint32_t val)
{
    assert(p != NULL);
    p->height = val;
}

uint32_t media_blob_height(MediaBlob p)
{
    assert(p != NULL);
    return p->height;
}

void media_blob_set_type(MediaBlob p, uint32_t val)
{
    assert(p != NULL);
    p->type = val;
}

uint32_t media_blob_type(MediaBlob p)
{
    assert(p != NULL);
    return p->type;
}

void media_blob_set_status(MediaBlob p, uint32_t val)
{
    assert(p != NULL);
    p->status = val;
}

uint32_t media_blob_status(MediaBlob p)
{
    assert(p != NULL);
    return p->status;
}

void media_blob_set_flags(MediaBlob p, uint32_t val)
{
    assert(p != NULL);
    p->flags = val;
}

uint32_t media_blob_flags(MediaBlob p)
{
    assert(p != NULL);
    return p->flags;
}

void media_blob_set_mime_type(MediaBlob p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->mime_type);
    memcpy(p->mime_type, val, len + 1);
}

const char *media_blob_mime_type(MediaBlob p)
{
    assert(p != NULL);
    return p->mime_type;
}

void media_blob_set_sha256(MediaBlob p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->sha256);
    memcpy(p->sha256, val, len + 1);
}

const char *media_blob_sha256(MediaBlob p)
{
    assert(p != NULL);
    return p->sha256;
}

status_t media_blob_write(MediaBlob p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_uint64(conn, p->filesize)
    ||  !writebuf_uint64(conn, p->references)
    ||  !writebuf_uint64(conn, p->duration_ms)
    ||  !writebuf_uint32(conn, p->width)
    ||  !writebuf_uint32(conn, p->height)
    ||  !writebuf_uint32(conn, p->type)
    ||  !writebuf_uint32(conn, p->status)
    ||  !writebuf_uint32(conn, p->flags)
    ||  !writebuf_string(conn, p->mime_type)
    ||  !writebuf_string(conn, p->sha256)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t media_blob_recv(MediaBlob p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_uint64(conn, &p->filesize)
    ||  !readbuf_uint64(conn, &p->references)
    ||  !readbuf_uint64(conn, &p->duration_ms)
    ||  !readbuf_uint32(conn, &p->width)
    ||  !readbuf_uint32(conn, &p->height)
    ||  !readbuf_uint32(conn, &p->type)
    ||  !readbuf_uint32(conn, &p->status)
    ||  !readbuf_uint32(conn, &p->flags)
    ||  !readbuf_string(conn, p->mime_type, sizeof p->mime_type)
    ||  !readbuf_string(conn, p->sha256, sizeof p->sha256)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
