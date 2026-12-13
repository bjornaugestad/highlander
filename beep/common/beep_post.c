#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_post_internal.h>
#include <cbuf.h>

Post post_new(void)
{
    Post new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return post_init(new);
}

void post_free(Post p)
{
    free(p);
}

uint32_t post_size(void)
{
    return sizeof (struct post_tag);
}

Post post_init(void *mem)
{
    assert(mem != NULL);

    Post p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t post_size_t(Post p)
{
    assert(p != NULL);
    return sizeof *p;
}

void post_set_id(Post p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t post_id(Post p)
{
    assert(p != NULL);
    return p->id;
}

void post_set_user_id(Post p, dbid_t val)
{
    assert(p != NULL);
    p->user_id = val;
}

dbid_t post_user_id(Post p)
{
    assert(p != NULL);
    return p->user_id;
}

void post_set_sub_id(Post p, dbid_t val)
{
    assert(p != NULL);
    p->sub_id = val;
}

dbid_t post_sub_id(Post p)
{
    assert(p != NULL);
    return p->sub_id;
}

void post_set_created(Post p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp post_created(Post p)
{
    assert(p != NULL);
    return p->created;
}

void post_set_modified(Post p, timestamp val)
{
    assert(p != NULL);
    p->modified = val;
}

timestamp post_modified(Post p)
{
    assert(p != NULL);
    return p->modified;
}

void post_set_upvotes(Post p, uint64_t val)
{
    assert(p != NULL);
    p->upvotes = val;
}

uint64_t post_upvotes(Post p)
{
    assert(p != NULL);
    return p->upvotes;
}

void post_set_downvotes(Post p, uint64_t val)
{
    assert(p != NULL);
    p->downvotes = val;
}

uint64_t post_downvotes(Post p)
{
    assert(p != NULL);
    return p->downvotes;
}

void post_set_positive_moderations(Post p, uint64_t val)
{
    assert(p != NULL);
    p->positive_moderations = val;
}

uint64_t post_positive_moderations(Post p)
{
    assert(p != NULL);
    return p->positive_moderations;
}

void post_set_negative_moderations(Post p, uint64_t val)
{
    assert(p != NULL);
    p->negative_moderations = val;
}

uint64_t post_negative_moderations(Post p)
{
    assert(p != NULL);
    return p->negative_moderations;
}

void post_set_flags(Post p, uint32_t val)
{
    assert(p != NULL);
    p->flags = val;
}

uint32_t post_flags(Post p)
{
    assert(p != NULL);
    return p->flags;
}

void post_set_title(Post p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->title);
    memcpy(p->title, val, n + 1);
}

const char *post_title(Post p)
{
    assert(p != NULL);
    return p->title;
}

void post_set_url(Post p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->url);
    memcpy(p->url, val, n + 1);
}

const char *post_url(Post p)
{
    assert(p != NULL);
    return p->url;
}

void post_set_text(Post p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->text);
    memcpy(p->text, val, n + 1);
}

const char *post_text(Post p)
{
    assert(p != NULL);
    return p->text;
}

status_t post_write(Post p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->user_id)
    ||  !writebuf_int64(conn, p->sub_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int64(conn, p->modified)
    ||  !writebuf_uint64(conn, p->upvotes)
    ||  !writebuf_uint64(conn, p->downvotes)
    ||  !writebuf_uint64(conn, p->positive_moderations)
    ||  !writebuf_uint64(conn, p->negative_moderations)
    ||  !writebuf_uint32(conn, p->flags)
    ||  !writebuf_string(conn, p->title)
    ||  !writebuf_string(conn, p->url)
    ||  !writebuf_string(conn, p->text)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t post_recv(Post p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->user_id)
    ||  !readbuf_int64(conn, &p->sub_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int64(conn, &p->modified)
    ||  !readbuf_uint64(conn, &p->upvotes)
    ||  !readbuf_uint64(conn, &p->downvotes)
    ||  !readbuf_uint64(conn, &p->positive_moderations)
    ||  !readbuf_uint64(conn, &p->negative_moderations)
    ||  !readbuf_uint32(conn, &p->flags)
    ||  !readbuf_string(conn, p->title, sizeof p->title)
    ||  !readbuf_string(conn, p->url, sizeof p->url)
    ||  !readbuf_string(conn, p->text, sizeof p->text)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
