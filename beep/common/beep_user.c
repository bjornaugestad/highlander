#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <beep_user_internal.h>
#include <cbuf.h>

timestamp user_created(User u)
{
    assert(u != NULL);
    return u->created;
}

uint32_t user_size(void)
{
    return sizeof (struct user_tag);
}

User user_new(void)
{
    User new = malloc(sizeof *new);
    if (new == NULL)
        return NULL;

    return user_init(new);
}

User user_init(void *mem)
{
    User u = mem;
    memset(u, 0, sizeof *u);
    return u;
}

void user_free(User u)
{
    if (u) {
        free(u);
    }
}

size_t user_size_t(User u)
{
    return sizeof *u;
}

void user_set_id(User u, dbid_t id)
{
    assert(u != NULL);
    // assert(id != 0); // reserved
    u->id = id;
}

void user_set_created(User u, timestamp t)
{
    assert(u != NULL);
    u->created = t;
}

void user_set_name(User u, const char *val)
{
    assert(u != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof u->name);
    memcpy(u->name, val, n + 1);
}

void user_set_nick(User u, const char *val)
{
    assert(u != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof u->nick);
    memcpy(u->nick, val, n + 1);
}

void user_set_email(User u, const char *val)
{
    assert(u != NULL);
    assert(val != NULL);

    size_t n = strlen(val);
    assert(n < sizeof u->email);
    memcpy(u->email, val, n + 1);
}

dbid_t user_id(User u)
{
    assert(u != NULL);
    return u->id;
}

const char * user_name(User u)
{
    assert(u != NULL);
    return u->name;
}

const char * user_nick(User u)
{
    assert(u != NULL);
    return u->nick;
}

const char * user_email(User u)
{
    assert(u != NULL);
    return u->email;
}


void user_set_modified(User u, timestamp val)
{
    assert(u != NULL);
    u->modified = val;
}

timestamp user_modified(User u)
{
    assert(u != NULL);
    return u->modified;
}

void user_set_deleted(User u, timestamp val)
{
    assert(u != NULL);
    u->deleted = val;
}

timestamp user_deleted(User u)
{
    assert(u != NULL);
    return u->deleted;
}

void user_set_flags(User u, uint64_t val)
{
    assert(u != NULL);
    u->flags = val;
}

uint64_t user_flags(User u)
{
    assert(u != NULL);
    return u->flags;
}

void user_set_cannot_log_in_until(User u, timestamp val)
{
    assert(u != NULL);
    u->cannot_log_in_until = val;
}

timestamp user_cannot_log_in_until(User u)
{
    assert(u != NULL);
    return u->cannot_log_in_until;
}

void user_set_cannot_post_until(User u, timestamp val)
{
    assert(u != NULL);
    u->cannot_post_until = val;
}

timestamp user_cannot_post_until(User u)
{
    assert(u != NULL);
    return u->cannot_post_until;
}

void user_set_cannot_moderate_until(User u, timestamp val)
{
    assert(u != NULL);
    u->cannot_moderate_until = val;
}

timestamp user_cannot_moderate_until(User u)
{
    assert(u != NULL);
    return u->cannot_moderate_until;
}

void user_set_cannot_metamoderate_until(User u, timestamp val)
{
    assert(u != NULL);
    u->cannot_metamoderate_until = val;
}

timestamp user_cannot_metamoderate_until(User u)
{
    assert(u != NULL);
    return u->cannot_metamoderate_until;
}

void user_set_ghosted_until(User u, timestamp val)
{
    assert(u != NULL);
    u->ghosted_until = val;
}

timestamp user_ghosted_until(User u)
{
    assert(u != NULL);
    return u->ghosted_until;
}

void user_set_posts(User u, uint64_t val)
{
    assert(u != NULL);
    u->posts = val;
}

uint64_t user_posts(User u)
{
    assert(u != NULL);
    return u->posts;
}

void user_set_comments(User u, uint64_t val)
{
    assert(u != NULL);
    u->comments = val;
}

uint64_t user_comments(User u)
{
    assert(u != NULL);
    return u->comments;
}

void user_set_post_upvotes(User u, uint64_t val)
{
    assert(u != NULL);
    u->post_upvotes = val;
}

uint64_t user_post_upvotes(User u)
{
    assert(u != NULL);
    return u->post_upvotes;
}

void user_set_post_downvotes(User u, uint64_t val)
{
    assert(u != NULL);
    u->post_downvotes = val;
}

uint64_t user_post_downvotes(User u)
{
    assert(u != NULL);
    return u->post_downvotes;
}

void user_set_comment_upvotes(User u, uint64_t val)
{
    assert(u != NULL);
    u->comment_upvotes = val;
}

uint64_t user_comment_upvotes(User u)
{
    assert(u != NULL);
    return u->comment_upvotes;
}

void user_set_comment_downvotes(User u, uint64_t val)
{
    assert(u != NULL);
    u->comment_downvotes = val;
}

uint64_t user_comment_downvotes(User u)
{
    assert(u != NULL);
    return u->comment_downvotes;
}

void user_set_moderations_fair(User u, uint64_t val)
{
    assert(u != NULL);
    u->moderations_fair = val;
}

uint64_t user_moderations_fair(User u)
{
    assert(u != NULL);
    return u->moderations_fair;
}

void user_set_moderations_unfair(User u, uint64_t val)
{
    assert(u != NULL);
    u->moderations_unfair = val;
}

uint64_t user_moderations_unfair(User u)
{
    assert(u != NULL);
    return u->moderations_unfair;
}

void user_set_metamoderations_agreed(User u, uint64_t val)
{
    assert(u != NULL);
    u->metamoderations_agreed = val;
}

uint64_t user_metamoderations_agreed(User u)
{
    assert(u != NULL);
    return u->metamoderations_agreed;
}

void user_set_metamoderations_disagreed(User u, uint64_t val)
{
    assert(u != NULL);
    u->metamoderations_disagreed = val;
}

uint64_t user_metamoderations_disagreed(User u)
{
    assert(u != NULL);
    return u->metamoderations_disagreed;
}

void user_set_modpoints_expire(User u, timestamp val)
{
    assert(u != NULL);
    u->modpoints_expire = val;
}

timestamp user_modpoints_expire(User u)
{
    assert(u != NULL);
    return u->modpoints_expire;
}

void user_set_modpoints(User u, uint32_t val)
{
    assert(u != NULL);
    u->modpoints = val;
}

uint32_t user_modpoints(User u)
{
    assert(u != NULL);
    return u->modpoints;
}

// Send the user to the server for insertion into the database.
// We need a version, a request id, as well as payload.
status_t user_send(User u, connection conn)
{
    assert(u != NULL);

    struct beep_header h = {BEEP_VERSION, BEEP_USER_ADD};

    if (!writebuf_header(conn, &h))
        return failure;

    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, user_id(u))
    ||  !writebuf_string(conn, user_name(u))
    ||  !writebuf_string(conn, user_nick(u))
    ||  !writebuf_string(conn, user_email(u))
    ||  !writebuf_int64(conn, user_created(u))
    ||  !writebuf_int64(conn, u->modified)
    ||  !writebuf_int64(conn, u->deleted)
    ||  !writebuf_uint64(conn, u->flags)
    ||  !writebuf_int64(conn, u->cannot_log_in_until)
    ||  !writebuf_int64(conn, u->cannot_post_until)
    ||  !writebuf_int64(conn, u->cannot_moderate_until)
    ||  !writebuf_int64(conn, u->cannot_metamoderate_until)
    ||  !writebuf_int64(conn, u->ghosted_until)
    ||  !writebuf_uint64(conn, u->posts)
    ||  !writebuf_uint64(conn, u->comments)
    ||  !writebuf_uint64(conn, u->post_upvotes)
    ||  !writebuf_uint64(conn, u->post_downvotes)
    ||  !writebuf_uint64(conn, u->comment_upvotes)
    ||  !writebuf_uint64(conn, u->comment_downvotes)
    ||  !writebuf_uint64(conn, u->moderations_fair)
    ||  !writebuf_uint64(conn, u->moderations_unfair)
    ||  !writebuf_uint64(conn, u->metamoderations_agreed)
    ||  !writebuf_uint64(conn, u->metamoderations_disagreed)
    ||  !writebuf_int64(conn, u->modpoints_expire)
    ||  !writebuf_uint32(conn, u->modpoints)
    ||  !writebuf_object_end(conn))
        return failure;

    return connection_flush(conn);
}

// Read the user record in the same order as user_send().
status_t user_recv(User u, connection conn)
{
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &u->id)
    ||  !readbuf_string(conn, u->name, sizeof u->name)
    ||  !readbuf_string(conn, u->nick, sizeof u->nick)
    ||  !readbuf_string(conn, u->email, sizeof u->email)
    ||  !readbuf_int64(conn, &u->created)
    ||  !readbuf_int64(conn, &u->modified)
    ||  !readbuf_int64(conn, &u->deleted)
    ||  !readbuf_uint64(conn, &u->flags)
    ||  !readbuf_int64(conn, &u->cannot_log_in_until)
    ||  !readbuf_int64(conn, &u->cannot_post_until)
    ||  !readbuf_int64(conn, &u->cannot_moderate_until)
    ||  !readbuf_int64(conn, &u->cannot_metamoderate_until)
    ||  !readbuf_int64(conn, &u->ghosted_until)
    ||  !readbuf_uint64(conn, &u->posts)
    ||  !readbuf_uint64(conn, &u->comments)
    ||  !readbuf_uint64(conn, &u->post_upvotes)
    ||  !readbuf_uint64(conn, &u->post_downvotes)
    ||  !readbuf_uint64(conn, &u->comment_upvotes)
    ||  !readbuf_uint64(conn, &u->comment_downvotes)
    ||  !readbuf_uint64(conn, &u->moderations_fair)
    ||  !readbuf_uint64(conn, &u->moderations_unfair)
    ||  !readbuf_uint64(conn, &u->metamoderations_agreed)
    ||  !readbuf_uint64(conn, &u->metamoderations_disagreed)
    ||  !readbuf_int64(conn, &u->modpoints_expire)
    ||  !readbuf_uint32(conn, &u->modpoints)
    ||  !readbuf_object_end(conn))
        return failure;

    // Cool we now may have a deserialized User object.
    return success;
}
