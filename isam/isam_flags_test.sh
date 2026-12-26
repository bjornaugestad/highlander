#!/bin/sh
# Compile public API calls without linking or executing them.
set -eu

compile()
{
    "$@" -Werror=enum-conversion -fsyntax-only -x c - <<END
#include "isam.h"
void probe(struct isam_schema *, struct isam_env *, struct isam_cursor *);
void probe(struct isam_schema *s, struct isam_env *env, struct isam_cursor *c)
{
    struct isam_txn *tx;
    unsigned char row[8];
    (void)s;
    (void)env;
    (void)c;
    (void)row;
    (void)tx;
    $call;
}
END
}

call='isam_schema_add_index_part(s, 1, 0, 8, ISAM_KEY_UINT | ISAM_KEY_DESCENDING)'
compile "$@"

for call in \
    'isam_schema_add_primary(s, ISAM_TXN_READ)' \
    'isam_schema_add_index_part(s, 1, 0, 8, ISAM_INDEX_UNIQUE)' \
    'isam_tx_begin(env, ISAM_INDEX_DUPLICATES, &tx)' \
    'isam_cursor_read(c, row, NULL, ISAM_TXN_WRITE)' \
    '(void)(struct isam_index_spec){ .flags = ISAM_KEY_BYTES }' \
    'isam_cursor_start(c, NULL, 0, ISAM_INDEX_UNIQUE)'
do
    if message=$(LC_ALL=C compile "$@" 2>&1); then
        echo "Accepted mismatched enum in $call" >&2
        exit 1
    fi

    case $message in
        *enum-conversion*|*implicit-enum-enum-cast*) ;;
        *) echo "$message" >&2; exit 1 ;;
    esac
done
