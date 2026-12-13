#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_post_report_internal.h>
#include <cbuf.h>

PostReport post_report_new(void)
{
    PostReport new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return post_report_init(new);
}

void post_report_free(PostReport p)
{
    free(p);
}

uint32_t post_report_size(void)
{
    return sizeof (struct post_report_tag);
}

PostReport post_report_init(void *mem)
{
    assert(mem != NULL);

    PostReport p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t post_report_size_t(PostReport p)
{
    assert(p != NULL);
    return sizeof *p;
}

void post_report_set_id(PostReport p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t post_report_id(PostReport p)
{
    assert(p != NULL);
    return p->id;
}

void post_report_set_post_id(PostReport p, dbid_t val)
{
    assert(p != NULL);
    p->post_id = val;
}

dbid_t post_report_post_id(PostReport p)
{
    assert(p != NULL);
    return p->post_id;
}

void post_report_set_sub_id(PostReport p, dbid_t val)
{
    assert(p != NULL);
    p->sub_id = val;
}

dbid_t post_report_sub_id(PostReport p)
{
    assert(p != NULL);
    return p->sub_id;
}

void post_report_set_reporter_id(PostReport p, dbid_t val)
{
    assert(p != NULL);
    p->reporter_id = val;
}

dbid_t post_report_reporter_id(PostReport p)
{
    assert(p != NULL);
    return p->reporter_id;
}

void post_report_set_resolved_by(PostReport p, dbid_t val)
{
    assert(p != NULL);
    p->resolved_by = val;
}

dbid_t post_report_resolved_by(PostReport p)
{
    assert(p != NULL);
    return p->resolved_by;
}

void post_report_set_created(PostReport p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp post_report_created(PostReport p)
{
    assert(p != NULL);
    return p->created;
}

void post_report_set_resolved(PostReport p, timestamp val)
{
    assert(p != NULL);
    p->resolved = val;
}

timestamp post_report_resolved(PostReport p)
{
    assert(p != NULL);
    return p->resolved;
}

void post_report_set_reason(PostReport p, uint32_t val)
{
    assert(p != NULL);
    p->reason = val;
}

uint32_t post_report_reason(PostReport p)
{
    assert(p != NULL);
    return p->reason;
}

void post_report_set_resolution(PostReport p, uint32_t val)
{
    assert(p != NULL);
    p->resolution = val;
}

uint32_t post_report_resolution(PostReport p)
{
    assert(p != NULL);
    return p->resolution;
}

void post_report_set_description(PostReport p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->description);
    memcpy(p->description, val, n + 1);
}

const char *post_report_description(PostReport p)
{
    assert(p != NULL);
    return p->description;
}

status_t post_report_write(PostReport p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->post_id)
    ||  !writebuf_int64(conn, p->sub_id)
    ||  !writebuf_int64(conn, p->reporter_id)
    ||  !writebuf_int64(conn, p->resolved_by)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int64(conn, p->resolved)
    ||  !writebuf_uint32(conn, p->reason)
    ||  !writebuf_uint32(conn, p->resolution)
    ||  !writebuf_string(conn, p->description)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t post_report_recv(PostReport p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->post_id)
    ||  !readbuf_int64(conn, &p->sub_id)
    ||  !readbuf_int64(conn, &p->reporter_id)
    ||  !readbuf_int64(conn, &p->resolved_by)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int64(conn, &p->resolved)
    ||  !readbuf_uint32(conn, &p->reason)
    ||  !readbuf_uint32(conn, &p->resolution)
    ||  !readbuf_string(conn, p->description, sizeof p->description)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
