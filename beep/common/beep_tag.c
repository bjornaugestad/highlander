#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_tag_internal.h>
#include <cbuf.h>

Tag tag_new(void)
{
    Tag new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return tag_init(new);
}

void tag_free(Tag p)
{
    free(p);
}

uint32_t tag_size(void)
{
    return sizeof (struct tag_tag);
}

Tag tag_init(void *mem)
{
    assert(mem != NULL);

    Tag p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t tag_size_t(Tag p)
{
    assert(p != NULL);
    return sizeof *p;
}

void tag_set_id(Tag p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t tag_id(Tag p)
{
    assert(p != NULL);
    return p->id;
}

void tag_set_created(Tag p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp tag_created(Tag p)
{
    assert(p != NULL);
    return p->created;
}

void tag_set_posts(Tag p, uint64_t val)
{
    assert(p != NULL);
    p->posts = val;
}

uint64_t tag_posts(Tag p)
{
    assert(p != NULL);
    return p->posts;
}

void tag_set_name(Tag p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);
    size_t len = strlen(val);
    assert(len < sizeof p->name);
    memcpy(p->name, val, len + 1);
}

const char *tag_name(Tag p)
{
    assert(p != NULL);
    return p->name;
}

status_t tag_write(Tag p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_uint64(conn, p->posts)
    ||  !writebuf_string(conn, p->name)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t tag_recv(Tag p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_uint64(conn, &p->posts)
    ||  !readbuf_string(conn, p->name, sizeof p->name)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
