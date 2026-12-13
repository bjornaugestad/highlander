#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_vote_internal.h>
#include <cbuf.h>

Vote vote_new(void)
{
    Vote new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return vote_init(new);
}

void vote_free(Vote p)
{
    free(p);
}

uint32_t vote_size(void)
{
    return sizeof (struct vote_tag);
}

Vote vote_init(void *mem)
{
    assert(mem != NULL);

    Vote p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t vote_size_t(Vote p)
{
    assert(p != NULL);
    return sizeof *p;
}

void vote_set_created(Vote p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp vote_created(Vote p)
{
    assert(p != NULL);
    return p->created;
}

void vote_set_upvotes(Vote p, int32_t val)
{
    assert(p != NULL);
    p->upvotes = val;
}

int32_t vote_upvotes(Vote p)
{
    assert(p != NULL);
    return p->upvotes;
}

void vote_set_downvotes(Vote p, int32_t val)
{
    assert(p != NULL);
    p->downvotes = val;
}

int32_t vote_downvotes(Vote p)
{
    assert(p != NULL);
    return p->downvotes;
}

status_t vote_write(Vote p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int32(conn, p->upvotes)
    ||  !writebuf_int32(conn, p->downvotes)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t vote_recv(Vote p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int32(conn, &p->upvotes)
    ||  !readbuf_int32(conn, &p->downvotes)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
