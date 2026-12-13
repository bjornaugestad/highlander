# Beep database CLI tools

These tools use the public libbeepdb_client API and TCP to localhost.
They do not access Berkeley DB or bypass the daemon. The default port
is 3000; specify `-p port` before positional arguments to override it.

    beep_user_add [-p port] name nick email created [recommended_by_user]
    beep_user_get [-p port] id field
    beep_user_get [-p port] name|nick|email key field
    beep_user_delete [-p port] id
    beep_user_update [-p port] id field value
    beep_user_update [-p port] id flags set clear
    beep_user_update [-p port] id modpoints points expires

All numeric arguments are decimal. Timestamps are supplied by the
caller. Add prints the assigned ID; get prints one field followed by a
newline; update has no stdout output. String fields are printed raw.

Exit codes: 0 success, 1 transport/other error, 2 invalid command-line
syntax, 3 duplicate key, 4 not found, 5 EAGAIN, and
6 invalid operation or value, 7 referenced record (EBUSY).
Diagnostics go to stderr. A transport
or output failure does not imply that a database operation rolled back.
The tools do not retry mutations automatically.

The supported get fields are the names of the public User getters
without the `user_` prefix. Update accepts name, nick, email, deleted,
cannot_log_in_until, cannot_post_until, cannot_moderate_until,
cannot_metamoderate_until, cannot_recommend_until, ghosted_until,
flags and modpoints. Delete removes a user physically, subject to the
existing foreign-key constraints. It has no stdout output.

The tools are built by `make` and exercised by `make check-beep`.
