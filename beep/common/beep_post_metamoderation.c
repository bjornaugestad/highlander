#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_post_metamoderation_internal.h>
#include <cbuf.h>

PostMetamoderation post_metamoderation_new(void)
{
    PostMetamoderation new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return post_metamoderation_init(new);
}

void post_metamoderation_free(PostMetamoderation p)
{
    free(p);
}

uint32_t post_metamoderation_size(void)
{
    return sizeof (struct post_metamoderation_tag);
}

PostMetamoderation post_metamoderation_init(void *mem)
{
    assert(mem != NULL);

    PostMetamoderation p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t post_metamoderation_size_t(PostMetamoderation p)
{
    assert(p != NULL);
    return sizeof *p;
}

void post_metamoderation_set_id(PostMetamoderation p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t post_metamoderation_id(PostMetamoderation p)
{
    assert(p != NULL);
    return p->id;
}

void post_metamoderation_set_moderation_id(PostMetamoderation p, dbid_t val)
{
    assert(p != NULL);
    p->moderation_id = val;
}

dbid_t post_metamoderation_moderation_id(PostMetamoderation p)
{
    assert(p != NULL);
    return p->moderation_id;
}

void post_metamoderation_set_user_id(PostMetamoderation p, dbid_t val)
{
    assert(p != NULL);
    p->user_id = val;
}

dbid_t post_metamoderation_user_id(PostMetamoderation p)
{
    assert(p != NULL);
    return p->user_id;
}

void post_metamoderation_set_created(PostMetamoderation p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp post_metamoderation_created(PostMetamoderation p)
{
    assert(p != NULL);
    return p->created;
}

void post_metamoderation_set_verdict(PostMetamoderation p, int32_t val)
{
    assert(p != NULL);
    p->verdict = val;
}

int32_t post_metamoderation_verdict(PostMetamoderation p)
{
    assert(p != NULL);
    return p->verdict;
}

status_t post_metamoderation_write(PostMetamoderation p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->moderation_id)
    ||  !writebuf_int64(conn, p->user_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int32(conn, p->verdict)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t post_metamoderation_recv(PostMetamoderation p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->moderation_id)
    ||  !readbuf_int64(conn, &p->user_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int32(conn, &p->verdict)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
