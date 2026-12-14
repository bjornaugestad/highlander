#ifndef BEEP_CONSTANTS_H
#define BEEP_CONSTANTS_H

// Some constants
#define NAME_MAX 50
#define EMAIL_MAX 500
#define NICK_MAX NAME_MAX
#define TEXT_MAX 1023

// Media blob publication state. Pending is the zero-initialized state.
#define MEDIA_PENDING      0
#define MEDIA_APPROVED     1
#define MEDIA_QUARANTINED  2
#define MEDIA_REJECTED     3

// FIRST OF ALL, so we never forget: Message IDs. Each server request
// has an ID which must be unique and will be used by the dispatcher
// to locate the handler function.
//
// These constants come to the server via the request header. They
// MUST be unique so parsing of payload works as expected.
#define BEEP_USER_ADD 0x01
#define BEEP_USER_DEL 0x02
#define BEEP_USER_GET 0x04
// 0x03 was reserved for whole-record updates; do not reuse it.
#define BEEP_USER_GET_BY_ID 0x05
#define BEEP_USER_UPDATE_NAME                       0x06
#define BEEP_USER_UPDATE_NICK                       0x07
#define BEEP_USER_UPDATE_EMAIL                      0x08
#define BEEP_USER_UPDATE_DELETED                    0x09
#define BEEP_USER_UPDATE_CANNOT_LOG_IN_UNTIL        0x0a
#define BEEP_USER_UPDATE_CANNOT_POST_UNTIL          0x0b
#define BEEP_USER_UPDATE_CANNOT_MODERATE_UNTIL      0x0c
#define BEEP_USER_UPDATE_CANNOT_METAMODERATE_UNTIL  0x0d
#define BEEP_USER_UPDATE_GHOSTED_UNTIL              0x0e
#define BEEP_USER_UPDATE_FLAGS                      0x0f
#define BEEP_USER_UPDATE_MODPOINTS                  0x10

#define BEEP_USER_UPDATE_CANNOT_RECOMMEND_UNTIL     0x11

#define BEEP_USER_GET_BY_NAME                       0x12
#define BEEP_USER_GET_BY_NICK                       0x13
#define BEEP_USER_GET_BY_EMAIL                      0x14

#define BEEP_USER_LIST                              0x15
#define BEEP_USER_LIST_RECOMMENDED_BY               0x16

// Maximum number of records in a single list reply.
#define BEEP_USER_PAGE_MAX 64u

// Sub requests.
#define BEEP_SUB_ADD                0x20
#define BEEP_SUB_GET_BY_ID          0x21
#define BEEP_SUB_GET_BY_NAME        0x22
#define BEEP_SUB_UPDATE_NAME        0x23
#define BEEP_SUB_UPDATE_TITLE       0x24
#define BEEP_SUB_UPDATE_DESCRIPTION 0x25
#define BEEP_SUB_UPDATE_FLAGS       0x26
#define BEEP_SUB_DELETE             0x27
#define BEEP_SUB_LIST               0x28
#define BEEP_SUB_LIST_BY_CREATOR    0x29

#define BEEP_SUB_PAGE_MAX 64u

// Subscriber requests.
#define BEEP_SUBSCRIBER_ADD          0x30
#define BEEP_SUBSCRIBER_GET          0x31
#define BEEP_SUBSCRIBER_DELETE       0x32
#define BEEP_SUBSCRIBER_LIST_BY_SUB  0x33
#define BEEP_SUBSCRIBER_LIST_BY_USER 0x34

#define BEEP_SUBSCRIBER_PAGE_MAX 64u

// Moderator requests.
#define BEEP_MODERATOR_ADD                0x40
#define BEEP_MODERATOR_GET                0x41
#define BEEP_MODERATOR_DELETE             0x42
#define BEEP_MODERATOR_LIST_BY_SUB        0x43
#define BEEP_MODERATOR_LIST_BY_USER       0x44
#define BEEP_MODERATOR_UPDATE_PERMISSIONS 0x45

#define BEEP_MODERATOR_PAGE_MAX 64u

// Rule requests.
#define BEEP_RULE_ADD              0x50
#define BEEP_RULE_GET_BY_ID        0x51
#define BEEP_RULE_UPDATE_TEXT      0x52
#define BEEP_RULE_UPDATE_POSITION  0x53
#define BEEP_RULE_DELETE           0x54
#define BEEP_RULE_LIST_BY_SUB      0x55

#define BEEP_RULE_PAGE_MAX 64u

// Blocked user requests.
#define BEEP_BLOCKED_USER_ADD            0x60
#define BEEP_BLOCKED_USER_GET            0x61
#define BEEP_BLOCKED_USER_DELETE         0x62
#define BEEP_BLOCKED_USER_LIST_BY_SUB    0x63
#define BEEP_BLOCKED_USER_LIST_BY_USER   0x64
#define BEEP_BLOCKED_USER_UPDATE_EXPIRES 0x65
#define BEEP_BLOCKED_USER_UPDATE_REASON  0x66

#define BEEP_BLOCKED_USER_PAGE_MAX 64u

// Post requests.
#define BEEP_POST_ADD                  0x70
#define BEEP_POST_GET_BY_ID            0x71
#define BEEP_POST_UPDATE_TITLE         0x72
#define BEEP_POST_UPDATE_URL           0x73
#define BEEP_POST_UPDATE_TEXT          0x74
#define BEEP_POST_UPDATE_FLAGS         0x75
#define BEEP_POST_DELETE               0x76
#define BEEP_POST_LIST_BY_SUB          0x77
#define BEEP_POST_LIST_BY_USER         0x78

#define BEEP_POST_PAGE_MAX 64u

// Comment requests.
#define BEEP_COMMENT_ADD             0x80
#define BEEP_COMMENT_GET_BY_ID       0x81
#define BEEP_COMMENT_UPDATE_TEXT     0x82
#define BEEP_COMMENT_UPDATE_FLAGS    0x83
#define BEEP_COMMENT_DELETE          0x84
#define BEEP_COMMENT_LIST_BY_POST    0x85
#define BEEP_COMMENT_LIST_BY_USER    0x86
#define BEEP_COMMENT_LIST_BY_PARENT  0x87

#define BEEP_COMMENT_PAGE_MAX 64u

// Post vote requests.
#define BEEP_POST_VOTE_SET          0x90
#define BEEP_POST_VOTE_GET          0x91
#define BEEP_POST_VOTE_DELETE       0x92
#define BEEP_POST_VOTE_LIST_BY_POST 0x93
#define BEEP_POST_VOTE_LIST_BY_USER 0x94

// Comment vote requests.
#define BEEP_COMMENT_VOTE_SET             0xa0
#define BEEP_COMMENT_VOTE_GET             0xa1
#define BEEP_COMMENT_VOTE_DELETE          0xa2
#define BEEP_COMMENT_VOTE_LIST_BY_COMMENT 0xa3
#define BEEP_COMMENT_VOTE_LIST_BY_USER    0xa4

#define BEEP_VOTE_PAGE_MAX 64u

// Wire reply codes, independent of OS errno and BDB return values.
#define BEEP_STATUS_OK      0
#define BEEP_STATUS_INVALID 1
#define BEEP_STATUS_EXISTS  2
#define BEEP_STATUS_RETRY   3
#define BEEP_STATUS_IO      4
#define BEEP_STATUS_NOTFOUND 5
#define BEEP_STATUS_BUSY     6



#endif

