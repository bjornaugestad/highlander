#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <beep_rule_internal.h>
#include <cbuf.h>

Rule rule_new(void)
{
    Rule new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return rule_init(new);
}

void rule_free(Rule p)
{
    free(p);
}

uint32_t rule_size(void)
{
    return sizeof (struct rule_tag);
}

Rule rule_init(void *mem)
{
    assert(mem != NULL);

    Rule p = mem;
    memset(p, 0, sizeof *p);
    return p;
}

size_t rule_size_t(Rule p)
{
    assert(p != NULL);
    return sizeof *p;
}

void rule_set_id(Rule p, dbid_t val)
{
    assert(p != NULL);
    p->id = val;
}

dbid_t rule_id(Rule p)
{
    assert(p != NULL);
    return p->id;
}

void rule_set_sub_id(Rule p, dbid_t val)
{
    assert(p != NULL);
    p->sub_id = val;
}

dbid_t rule_sub_id(Rule p)
{
    assert(p != NULL);
    return p->sub_id;
}

void rule_set_position(Rule p, uint32_t val)
{
    assert(p != NULL);
    p->position = val;
}

uint32_t rule_position(Rule p)
{
    assert(p != NULL);
    return p->position;
}

void rule_set_text(Rule p, const char *val)
{
    assert(p != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof p->text);
    memcpy(p->text, val, n + 1);
}

const char *rule_text(Rule p)
{
    assert(p != NULL);
    return p->text;
}

status_t rule_write(Rule p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, p->id)
    ||  !writebuf_int64(conn, p->sub_id)
    ||  !writebuf_uint32(conn, p->position)
    ||  !writebuf_string(conn, p->text)
    ||  !writebuf_object_end(conn))
        return failure;

    return success;
}

status_t rule_recv(Rule p, connection conn)
{
    assert(p != NULL);
    assert(conn != NULL);

    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &p->id)
    ||  !readbuf_int64(conn, &p->sub_id)
    ||  !readbuf_uint32(conn, &p->position)
    ||  !readbuf_string(conn, p->text, sizeof p->text)
    ||  !readbuf_object_end(conn))
        return failure;

    return success;
}
