#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_comment_report_internal.h>
#include <cbuf.h>

CommentReport comment_report_new(void)
{
    CommentReport new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return comment_report_init(new);
}

void comment_report_free(CommentReport p)
{
    free(p);
}

uint32_t comment_report_size(void)
{
    return sizeof (struct comment_report_tag);
}

CommentReport comment_report_init(void *mem)
{
    assert(mem != NULL);

    CommentReport p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t comment_report_size_t(CommentReport p)
{
    assert(p != NULL);
    return sizeof *p;
}

void comment_report_set_id(CommentReport p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t comment_report_id(CommentReport p)
{
    assert(p != NULL);
    return p->id;
}

void comment_report_set_comment_id(CommentReport p, dbid_t val)
{
    assert(p != NULL);
    p->comment_id = val;
}

dbid_t comment_report_comment_id(CommentReport p)
{
    assert(p != NULL);
    return p->comment_id;
}

void comment_report_set_sub_id(CommentReport p, dbid_t val)
{
    assert(p != NULL);
    p->sub_id = val;
}

dbid_t comment_report_sub_id(CommentReport p)
{
    assert(p != NULL);
    return p->sub_id;
}

void comment_report_set_reporter_id(CommentReport p, dbid_t val)
{
    assert(p != NULL);
    p->reporter_id = val;
}

dbid_t comment_report_reporter_id(CommentReport p)
{
    assert(p != NULL);
    return p->reporter_id;
}

void comment_report_set_resolved_by(CommentReport p, dbid_t val)
{
    assert(p != NULL);
    p->resolved_by = val;
}

dbid_t comment_report_resolved_by(CommentReport p)
{
    assert(p != NULL);
    return p->resolved_by;
}

void comment_report_set_created(CommentReport p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp comment_report_created(CommentReport p)
{
    assert(p != NULL);
    return p->created;
}

void comment_report_set_resolved(CommentReport p, timestamp val)
{
    assert(p != NULL);
    p->resolved = val;
}

timestamp comment_report_resolved(CommentReport p)
{
    assert(p != NULL);
    return p->resolved;
}

void comment_report_set_reason(CommentReport p, uint32_t val)
{
    assert(p != NULL);
    p->reason = val;
}

uint32_t comment_report_reason(CommentReport p)
{
    assert(p != NULL);
    return p->reason;
}

void comment_report_set_resolution(CommentReport p, uint32_t val)
{
    assert(p != NULL);
    p->resolution = val;
}

uint32_t comment_report_resolution(CommentReport p)
{
    assert(p != NULL);
    return p->resolution;
}

void comment_report_set_description(CommentReport p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->description);
    memcpy(p->description, val, n + 1);
}

const char *comment_report_description(CommentReport p)
{
    assert(p != NULL);
    return p->description;
}

status_t comment_report_write(CommentReport p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->comment_id)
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

status_t comment_report_recv(CommentReport p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->comment_id)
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
