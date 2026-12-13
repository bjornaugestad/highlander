#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_media_scan_internal.h>
#include <cbuf.h>

MediaScan media_scan_new(void)
{
    MediaScan new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return media_scan_init(new);
}

void media_scan_free(MediaScan p)
{
    free(p);
}

uint32_t media_scan_size(void)
{
    return sizeof (struct media_scan_tag);
}

MediaScan media_scan_init(void *mem)
{
    assert(mem != NULL);

    MediaScan p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t media_scan_size_t(MediaScan p)
{
    assert(p != NULL);
    return sizeof *p;
}

void media_scan_set_id(MediaScan p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t media_scan_id(MediaScan p)
{
    assert(p != NULL);
    return p->id;
}

void media_scan_set_blob_id(MediaScan p, dbid_t val)
{
    assert(p != NULL);
    p->blob_id = val;
}

dbid_t media_scan_blob_id(MediaScan p)
{
    assert(p != NULL);
    return p->blob_id;
}

void media_scan_set_created(MediaScan p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp media_scan_created(MediaScan p)
{
    assert(p != NULL);
    return p->created;
}

void media_scan_set_verdict(MediaScan p, uint32_t val)
{
    assert(p != NULL);
    p->verdict = val;
}

uint32_t media_scan_verdict(MediaScan p)
{
    assert(p != NULL);
    return p->verdict;
}

void media_scan_set_confidence(MediaScan p, uint32_t val)
{
    assert(p != NULL);
    p->confidence = val;
}

uint32_t media_scan_confidence(MediaScan p)
{
    assert(p != NULL);
    return p->confidence;
}

void media_scan_set_model(MediaScan p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->model);
    memcpy(p->model, val, len + 1);
}

const char *media_scan_model(MediaScan p)
{
    assert(p != NULL);
    return p->model;
}

void media_scan_set_model_version(MediaScan p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->model_version);
    memcpy(p->model_version, val, len + 1);
}

const char *media_scan_model_version(MediaScan p)
{
    assert(p != NULL);
    return p->model_version;
}

void media_scan_set_details(MediaScan p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->details);
    memcpy(p->details, val, len + 1);
}

const char *media_scan_details(MediaScan p)
{
    assert(p != NULL);
    return p->details;
}

status_t media_scan_write(MediaScan p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->blob_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_uint32(conn, p->verdict)
    ||  !writebuf_uint32(conn, p->confidence)
    ||  !writebuf_string(conn, p->model)
    ||  !writebuf_string(conn, p->model_version)
    ||  !writebuf_string(conn, p->details)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t media_scan_recv(MediaScan p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->blob_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_uint32(conn, &p->verdict)
    ||  !readbuf_uint32(conn, &p->confidence)
    ||  !readbuf_string(conn, p->model, sizeof p->model)
    ||  !readbuf_string(conn, p->model_version, sizeof p->model_version)
    ||  !readbuf_string(conn, p->details, sizeof p->details)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
