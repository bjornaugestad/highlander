#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_comment_internal.h>
#include <cbuf.h>

Comment comment_new(void)
{
    Comment new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return comment_init(new);
}

void comment_free(Comment p)
{
    free(p);
}

uint32_t comment_size(void)
{
    return sizeof (struct comment_tag);
}

Comment comment_init(void *mem)
{
    assert(mem != NULL);

    Comment p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t comment_size_t(Comment p)
{
    assert(p != NULL);
    return sizeof *p;
}

void comment_set_id(Comment p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t comment_id(Comment p)
{
    assert(p != NULL);
    return p->id;
}

void comment_set_post_id(Comment p, dbid_t val)
{
    assert(p != NULL);
    p->post_id = val;
}

dbid_t comment_post_id(Comment p)
{
    assert(p != NULL);
    return p->post_id;
}

void comment_set_parent_id(Comment p, dbid_t val)
{
    assert(p != NULL);
    p->parent_id = val;
}

dbid_t comment_parent_id(Comment p)
{
    assert(p != NULL);
    return p->parent_id;
}

void comment_set_user_id(Comment p, dbid_t val)
{
    assert(p != NULL);
    p->user_id = val;
}

dbid_t comment_user_id(Comment p)
{
    assert(p != NULL);
    return p->user_id;
}

void comment_set_created(Comment p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp comment_created(Comment p)
{
    assert(p != NULL);
    return p->created;
}

void comment_set_modified(Comment p, timestamp val)
{
    assert(p != NULL);
    p->modified = val;
}

timestamp comment_modified(Comment p)
{
    assert(p != NULL);
    return p->modified;
}

void comment_set_upvotes(Comment p, uint64_t val)
{
    assert(p != NULL);
    p->upvotes = val;
}

uint64_t comment_upvotes(Comment p)
{
    assert(p != NULL);
    return p->upvotes;
}

void comment_set_downvotes(Comment p, uint64_t val)
{
    assert(p != NULL);
    p->downvotes = val;
}

uint64_t comment_downvotes(Comment p)
{
    assert(p != NULL);
    return p->downvotes;
}

void comment_set_positive_moderations(Comment p, uint64_t val)
{
    assert(p != NULL);
    p->positive_moderations = val;
}

uint64_t comment_positive_moderations(Comment p)
{
    assert(p != NULL);
    return p->positive_moderations;
}

void comment_set_negative_moderations(Comment p, uint64_t val)
{
    assert(p != NULL);
    p->negative_moderations = val;
}

uint64_t comment_negative_moderations(Comment p)
{
    assert(p != NULL);
    return p->negative_moderations;
}

void comment_set_flags(Comment p, uint32_t val)
{
    assert(p != NULL);
    p->flags = val;
}

uint32_t comment_flags(Comment p)
{
    assert(p != NULL);
    return p->flags;
}

void comment_set_text(Comment p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->text);
    memcpy(p->text, val, n + 1);
}

const char *comment_text(Comment p)
{
    assert(p != NULL);
    return p->text;
}

status_t comment_write(Comment p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->post_id)
    ||  !writebuf_int64(conn, p->parent_id)
    ||  !writebuf_int64(conn, p->user_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int64(conn, p->modified)
    ||  !writebuf_uint64(conn, p->upvotes)
    ||  !writebuf_uint64(conn, p->downvotes)
    ||  !writebuf_uint64(conn, p->positive_moderations)
    ||  !writebuf_uint64(conn, p->negative_moderations)
    ||  !writebuf_uint32(conn, p->flags)
    ||  !writebuf_string(conn, p->text)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t comment_recv(Comment p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->post_id)
    ||  !readbuf_int64(conn, &p->parent_id)
    ||  !readbuf_int64(conn, &p->user_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int64(conn, &p->modified)
    ||  !readbuf_uint64(conn, &p->upvotes)
    ||  !readbuf_uint64(conn, &p->downvotes)
    ||  !readbuf_uint64(conn, &p->positive_moderations)
    ||  !readbuf_uint64(conn, &p->negative_moderations)
    ||  !readbuf_uint32(conn, &p->flags)
    ||  !readbuf_string(conn, p->text, sizeof p->text)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
