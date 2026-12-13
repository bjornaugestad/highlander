#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_blocked_user_internal.h>
#include <cbuf.h>

BlockedUser blocked_user_new(void)
{
    BlockedUser new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return blocked_user_init(new);
}

void blocked_user_free(BlockedUser p)
{
    free(p);
}

uint32_t blocked_user_size(void)
{
    return sizeof (struct blocked_user_tag);
}

BlockedUser blocked_user_init(void *mem)
{
    assert(mem != NULL);

    BlockedUser p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t blocked_user_size_t(BlockedUser p)
{
    assert(p != NULL);
    return sizeof *p;
}

void blocked_user_set_moderator_id(BlockedUser p, dbid_t val)
{
    assert(p != NULL);
    p->moderator_id = val;
}

dbid_t blocked_user_moderator_id(BlockedUser p)
{
    assert(p != NULL);
    return p->moderator_id;
}

void blocked_user_set_created(BlockedUser p, timestamp val)
{
    assert(p != NULL);
    p->created = val;
}

timestamp blocked_user_created(BlockedUser p)
{
    assert(p != NULL);
    return p->created;
}

void blocked_user_set_expires(BlockedUser p, timestamp val)
{
    assert(p != NULL);
    p->expires = val;
}

timestamp blocked_user_expires(BlockedUser p)
{
    assert(p != NULL);
    return p->expires;
}

void blocked_user_set_reason(BlockedUser p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->reason);
    memcpy(p->reason, val, n + 1);
}

const char *blocked_user_reason(BlockedUser p)
{
    assert(p != NULL);
    return p->reason;
}

status_t blocked_user_write(BlockedUser p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->moderator_id)
    ||  !writebuf_int64(conn, p->created)
    ||  !writebuf_int64(conn, p->expires)
    ||  !writebuf_string(conn, p->reason)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t blocked_user_recv(BlockedUser p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->moderator_id)
    ||  !readbuf_int64(conn, &p->created)
    ||  !readbuf_int64(conn, &p->expires)
    ||  !readbuf_string(conn, p->reason, sizeof p->reason)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
