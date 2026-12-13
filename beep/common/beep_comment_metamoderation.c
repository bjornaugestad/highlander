#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_comment_metamoderation_internal.h>
#include <cbuf.h>

CommentMetamoderation comment_metamoderation_new(void)
{
    CommentMetamoderation new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return comment_metamoderation_init(new);
}

void comment_metamoderation_free(CommentMetamoderation p)
{
    free(p);
}

uint32_t comment_metamoderation_size(void)
{
    return sizeof (struct comment_metamoderation_tag);
}

CommentMetamoderation comment_metamoderation_init(void *mem)
{
    assert(mem != NULL);

    CommentMetamoderation p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t comment_metamoderation_size_t(CommentMetamoderation p)
{
    assert(p != NULL);
    return sizeof *p;
}

void comment_metamoderation_set_id(CommentMetamoderation p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t comment_metamoderation_id(CommentMetamoderation p)
{
    assert(p != NULL);
    return p->id;
}

void comment_metamoderation_set_moderation_id(CommentMetamoderation p, dbid_t val)
{
    assert(p != NULL);
    p->moderation_id = val;
}

dbid_t comment_metamoderation_moderation_id(CommentMetamoderation p)
{
    assert(p != NULL);
    return p->moderation_id;
}

void comment_metamoderation_set_user_id(CommentMetamoderation p, dbid_t val)
{
    assert(p != NULL);
    p->user_id = val;
}

dbid_t comment_metamoderation_user_id(CommentMetamoderation p)
{
    assert(p != NULL);
    return p->user_id;
}

void comment_metamoderation_set_created(CommentMetamoderation p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp comment_metamoderation_created(CommentMetamoderation p)
{
    assert(p != NULL);
    return p->created;
}

void comment_metamoderation_set_verdict(CommentMetamoderation p, int32_t val)
{
    assert(p != NULL);
    p->verdict = val;
}

int32_t comment_metamoderation_verdict(CommentMetamoderation p)
{
    assert(p != NULL);
    return p->verdict;
}

status_t comment_metamoderation_write(CommentMetamoderation p, connection conn)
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

status_t comment_metamoderation_recv(CommentMetamoderation p, connection conn)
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
