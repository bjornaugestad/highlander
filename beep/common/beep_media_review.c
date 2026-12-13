#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_media_review_internal.h>
#include <cbuf.h>

MediaReview media_review_new(void)
{
    MediaReview new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return media_review_init(new);
}

void media_review_free(MediaReview p)
{
    free(p);
}

uint32_t media_review_size(void)
{
    return sizeof (struct media_review_tag);
}

MediaReview media_review_init(void *mem)
{
    assert(mem != NULL);

    MediaReview p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t media_review_size_t(MediaReview p)
{
    assert(p != NULL);
    return sizeof *p;
}

void media_review_set_id(MediaReview p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t media_review_id(MediaReview p)
{
    assert(p != NULL);
    return p->id;
}

void media_review_set_blob_id(MediaReview p, dbid_t val)
{
    assert(p != NULL);
    p->blob_id = val;
}

dbid_t media_review_blob_id(MediaReview p)
{
    assert(p != NULL);
    return p->blob_id;
}

void media_review_set_reviewer_id(MediaReview p, dbid_t val)
{
    assert(p != NULL);
    p->reviewer_id = val;
}

dbid_t media_review_reviewer_id(MediaReview p)
{
    assert(p != NULL);
    return p->reviewer_id;
}

void media_review_set_created(MediaReview p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp media_review_created(MediaReview p)
{
    assert(p != NULL);
    return p->created;
}

void media_review_set_verdict(MediaReview p, uint32_t val)
{
    assert(p != NULL);
    p->verdict = val;
}

uint32_t media_review_verdict(MediaReview p)
{
    assert(p != NULL);
    return p->verdict;
}

void media_review_set_reason(MediaReview p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->reason);
    memcpy(p->reason, val, len + 1);
}

const char *media_review_reason(MediaReview p)
{
    assert(p != NULL);
    return p->reason;
}

status_t media_review_write(MediaReview p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->blob_id)
    ||  !writebuf_int64(conn, p->reviewer_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_uint32(conn, p->verdict)
    ||  !writebuf_string(conn, p->reason)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t media_review_recv(MediaReview p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->blob_id)
    ||  !readbuf_int64(conn, &p->reviewer_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_uint32(conn, &p->verdict)
    ||  !readbuf_string(conn, p->reason, sizeof p->reason)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
