#ifndef BEEP_DB_H
#define BEEP_DB_H

#include <stddef.h>
#include <stdint.h>
#include <meta_common.h>
#include <tcp_client.h>

#include <beep_datatypes.h>

// Going old-school here, ditching flatcc, xdr, and what else.
// We can always change our minds later.
// Internal aggregate header for persistent record definitions.
// boa@20251122
//

// Records shared by the client and the database server. New record layouts
// are provisional until the database API is implemented. Do not send raw
// structs over the wire; cbuf defines the wire representation.
// Layout: primary key, foreign keys, numeric fields (widest first),
// then strings (shortest first). Keep related fields together.
#include <beep_user_internal.h>
#include <beep_relation_key.h>
#include <beep_sub_internal.h>
#include <beep_post_internal.h>
#include <beep_comment_internal.h>
#include <beep_rule_internal.h>
#include <beep_moderator_internal.h>
#include <beep_subscriber_internal.h>
#include <beep_blocked_user_internal.h>
#include <beep_vote_internal.h>
#include <beep_post_moderation_internal.h>
#include <beep_post_metamoderation_internal.h>
#include <beep_post_report_internal.h>
#include <beep_saved_post_internal.h>
#include <beep_comment_moderation_internal.h>
#include <beep_comment_metamoderation_internal.h>
#include <beep_comment_report_internal.h>
#include <beep_saved_comment_internal.h>
#include <beep_moderation_log_internal.h>
#include <beep_ignored_user_internal.h>
#include <beep_message_internal.h>
#include <beep_notification_internal.h>
#include <beep_tag_internal.h>
#include <beep_post_tag_internal.h>
#include <beep_post_tag_key.h>
#include <beep_media_blob_internal.h>
#include <beep_media_internal.h>
#include <beep_post_media_key.h>
#include <beep_post_media_internal.h>
#include <beep_comment_media_key.h>
#include <beep_comment_media_internal.h>
#include <beep_media_scan_internal.h>
#include <beep_media_review_internal.h>

// So we have one Post, but what's many Posts?
// Array? Linked list? That's what we're trying to find out. If we lean into
// JSON syntax, we have something like [ Post{0,n} ] on the wire. When we
// read that in the client, we need to deal with n entries. We need a 
// container. list/dynamic array/realloc() array/. We care about clear code
// and good error handling, and reusability.

//int post_add(User, text_t text);
//int user_get_posts(User, Post);

#endif
