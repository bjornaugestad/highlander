#include <assert.h>
#include <errno.h>
#include <stdio.h>

#include <cbuf.h>
#include <beep_constants.h>
#include <bdb_server.h>

#include <dispatch.h>
#include <handlers_user.h>
#include <handlers_sub.h>
#include <handlers_subscriber.h>
#include <handlers_moderator.h>
#include <handlers_rule.h>
#include <handlers_blocked_user.h>
#include <handlers_post.h>
#include <handlers_comment.h>
#include <handlers_post_vote.h>
#include <handlers_comment_vote.h>

typedef status_t (*request_handler)(connection, uint16_t);

static const request_handler handlers[] = {
    [BEEP_SUB_ADD] = sub_add_handler,
    [BEEP_SUB_GET_BY_ID] = sub_get_handler,
    [BEEP_SUB_GET_BY_NAME] = sub_get_handler,
    [BEEP_SUB_UPDATE_NAME] = sub_change_handler,
    [BEEP_SUB_UPDATE_TITLE] = sub_change_handler,
    [BEEP_SUB_UPDATE_DESCRIPTION] = sub_change_handler,
    [BEEP_SUB_UPDATE_FLAGS] = sub_change_handler,
    [BEEP_SUB_DELETE] = sub_change_handler,
    [BEEP_SUB_LIST] = sub_list_handler,
    [BEEP_SUB_LIST_BY_CREATOR] = sub_list_handler,
    [BEEP_SUBSCRIBER_ADD] = subscriber_handler,
    [BEEP_SUBSCRIBER_GET] = subscriber_handler,
    [BEEP_SUBSCRIBER_DELETE] = subscriber_handler,
    [BEEP_SUBSCRIBER_LIST_BY_SUB] = subscriber_list_handler,
    [BEEP_SUBSCRIBER_LIST_BY_USER] = subscriber_list_handler,
    [BEEP_MODERATOR_ADD] = moderator_handler,
    [BEEP_MODERATOR_GET] = moderator_handler,
    [BEEP_MODERATOR_DELETE] = moderator_handler,
    [BEEP_MODERATOR_LIST_BY_SUB] = moderator_list_handler,
    [BEEP_MODERATOR_LIST_BY_USER] = moderator_list_handler,
    [BEEP_MODERATOR_UPDATE_PERMISSIONS] = moderator_update_handler,
    [BEEP_RULE_ADD] = rule_add_handler,
    [BEEP_RULE_GET_BY_ID] = rule_get_handler,
    [BEEP_RULE_UPDATE_TEXT] = rule_change_handler,
    [BEEP_RULE_UPDATE_POSITION] = rule_change_handler,
    [BEEP_RULE_DELETE] = rule_change_handler,
    [BEEP_RULE_LIST_BY_SUB] = rule_list_handler,
    [BEEP_BLOCKED_USER_ADD] = blocked_user_handler,
    [BEEP_BLOCKED_USER_GET] = blocked_user_handler,
    [BEEP_BLOCKED_USER_DELETE] = blocked_user_handler,
    [BEEP_BLOCKED_USER_LIST_BY_SUB] = blocked_user_list_handler,
    [BEEP_BLOCKED_USER_LIST_BY_USER] = blocked_user_list_handler,
    [BEEP_BLOCKED_USER_UPDATE_EXPIRES] = blocked_user_update_handler,
    [BEEP_BLOCKED_USER_UPDATE_REASON] = blocked_user_update_handler,
    [BEEP_POST_ADD] = post_add_handler,
    [BEEP_POST_GET_BY_ID] = post_get_handler,
    [BEEP_POST_UPDATE_TITLE] = post_change_handler,
    [BEEP_POST_UPDATE_URL] = post_change_handler,
    [BEEP_POST_UPDATE_TEXT] = post_change_handler,
    [BEEP_POST_UPDATE_FLAGS] = post_change_handler,
    [BEEP_POST_DELETE] = post_change_handler,
    [BEEP_POST_LIST_BY_SUB] = post_list_handler,
    [BEEP_POST_LIST_BY_USER] = post_list_handler,
    [BEEP_COMMENT_ADD] = comment_add_handler,
    [BEEP_COMMENT_GET_BY_ID] = comment_get_handler,
    [BEEP_COMMENT_UPDATE_TEXT] = comment_change_handler,
    [BEEP_COMMENT_UPDATE_FLAGS] = comment_change_handler,
    [BEEP_COMMENT_DELETE] = comment_change_handler,
    [BEEP_COMMENT_LIST_BY_POST] = comment_list_handler,
    [BEEP_COMMENT_LIST_BY_USER] = comment_list_handler,
    [BEEP_COMMENT_LIST_BY_PARENT] = comment_list_handler,
    [BEEP_POST_VOTE_SET] = post_vote_handler,
    [BEEP_POST_VOTE_GET] = post_vote_handler,
    [BEEP_POST_VOTE_DELETE] = post_vote_handler,
    [BEEP_POST_VOTE_LIST_BY_POST] = post_vote_list_handler,
    [BEEP_POST_VOTE_LIST_BY_USER] = post_vote_list_handler,
    [BEEP_COMMENT_VOTE_SET] = comment_vote_handler,
    [BEEP_COMMENT_VOTE_GET] = comment_vote_handler,
    [BEEP_COMMENT_VOTE_DELETE] = comment_vote_handler,
    [BEEP_COMMENT_VOTE_LIST_BY_COMMENT] = comment_vote_list_handler,
    [BEEP_COMMENT_VOTE_LIST_BY_USER] = comment_vote_list_handler,
    [BEEP_USER_ADD] = user_add_handler,
    [BEEP_USER_GET_BY_ID] = user_get_by_id_handler,
    [BEEP_USER_GET_BY_NAME] = user_get_by_key_handler,
    [BEEP_USER_GET_BY_NICK] = user_get_by_key_handler,
    [BEEP_USER_GET_BY_EMAIL] = user_get_by_key_handler,
    [BEEP_USER_LIST] = user_list_handler,
    [BEEP_USER_LIST_RECOMMENDED_BY] = user_list_handler,
    [BEEP_USER_DEL] = user_delete_handler,
    [BEEP_USER_UPDATE_NAME] = user_change_handler,
    [BEEP_USER_UPDATE_NICK] = user_change_handler,
    [BEEP_USER_UPDATE_EMAIL] = user_change_handler,
    [BEEP_USER_UPDATE_DELETED] = user_change_handler,
    [BEEP_USER_UPDATE_CANNOT_LOG_IN_UNTIL] = user_change_handler,
    [BEEP_USER_UPDATE_CANNOT_POST_UNTIL] = user_change_handler,
    [BEEP_USER_UPDATE_CANNOT_MODERATE_UNTIL] = user_change_handler,
    [BEEP_USER_UPDATE_CANNOT_METAMODERATE_UNTIL] = user_change_handler,
    [BEEP_USER_UPDATE_CANNOT_RECOMMEND_UNTIL] = user_change_handler,
    [BEEP_USER_UPDATE_GHOSTED_UNTIL] = user_change_handler,
    [BEEP_USER_UPDATE_FLAGS] = user_change_handler,
    [BEEP_USER_UPDATE_MODPOINTS] = user_change_handler,
};

uint16_t reply_status(int cause)
{
    assert(cause != 0);

    switch (cause) {
        case EINVAL: return BEEP_STATUS_INVALID;
        case EEXIST: return BEEP_STATUS_EXISTS;
        case EAGAIN: return BEEP_STATUS_RETRY;
        case ENOENT: return BEEP_STATUS_NOTFOUND;
        case EBUSY:  return BEEP_STATUS_BUSY;
        default:     return BEEP_STATUS_IO;
    }
}

// A handler's failure terminates the current connection.
void *beep_callback(void *arg)
{
    assert(arg != NULL);

    connection conn = arg;
    bdb_server srv = connection_arg2(conn);
    assert(srv != NULL);
    struct beep_header h;

    while (readbuf_header(conn, &h)) {
        if (h.version != BEEP_VERSION) {
            fprintf(stderr, "Unknown protocol version %d\n", h.version);
            break;
        }

        if (h.request >= sizeof handlers / sizeof *handlers
        ||  handlers[h.request] == NULL) {
            fprintf(stderr, "Unknown request %d\n", h.request);
            break;
        }

        // The header is valid; admit the handler or close the connection.
        if (!bdb_server_begin_request(srv))
            break;
        status_t rc = handlers[h.request](conn, h.request);
        bool accepting = bdb_server_end_request(srv);
        if (!rc || !accepting)
            break;
    }

    return NULL;
}
