#include "isam.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef CHECK_ISAM
static void check_stub(status_t result, const char *name)
{
    if (result != failure || errno != ENOSYS) {
        fprintf(stderr, "%s: expected failure/ENOSYS\n", name);
        exit(EXIT_FAILURE);
    }
}

static void check_env(void)
{
    struct isam_env *env = NULL;
    if (!isam_env_open(".", &env)) {
        perror("isam_env_open");
        exit(EXIT_FAILURE);
    }
    if (env == NULL) {
        fprintf(stderr, "isam_env_open: NULL environment\n");
        exit(EXIT_FAILURE);
    }
    if (!isam_env_close(env)) {
        perror("isam_env_close");
        exit(EXIT_FAILURE);
    }
    puts("ISAM environment lifecycle: OK");
}

int main(void)
{
    errno = 0;
    check_stub(isam_schema_create(NULL),
        "isam_schema_create");
    errno = 0;
    check_stub(isam_schema_destroy(NULL),
        "isam_schema_destroy");
    errno = 0;
    check_stub(isam_schema_set_record_lengths(NULL, 0, 0),
        "isam_schema_set_record_lengths");
    errno = 0;
    check_stub(isam_schema_add_index(NULL, 0, NULL, NULL),
        "isam_schema_add_index");
    errno = 0;
    check_stub(isam_index_def_add_part(NULL, 0, 0, 0),
        "isam_index_def_add_part");
    check_env();
    errno = 0;
    check_stub(isam_file_create(NULL, NULL, NULL),
        "isam_file_create");
    errno = 0;
    check_stub(isam_file_open(NULL, NULL, NULL),
        "isam_file_open");
    errno = 0;
    check_stub(isam_file_close(NULL),
        "isam_file_close");
    errno = 0;
    check_stub(isam_tx_begin(NULL, 0, NULL),
        "isam_tx_begin");
    errno = 0;
    check_stub(isam_tx_commit(NULL),
        "isam_tx_commit");
    errno = 0;
    check_stub(isam_tx_rollback(NULL),
        "isam_tx_rollback");
    errno = 0;
    check_stub(isam_record_insert(NULL, NULL, 0, NULL),
        "isam_record_insert");
    errno = 0;
    check_stub(isam_tx_record_insert(NULL, NULL, NULL, 0, NULL),
        "isam_tx_record_insert");
    errno = 0;
    check_stub(isam_record_get(NULL, 0, NULL, 0, NULL),
        "isam_record_get");
    errno = 0;
    check_stub(isam_tx_record_get(NULL, NULL, 0, NULL, 0, NULL),
        "isam_tx_record_get");
    errno = 0;
    check_stub(isam_record_update(NULL, 0, NULL, 0),
        "isam_record_update");
    errno = 0;
    check_stub(isam_tx_record_update(NULL, NULL, 0, NULL, 0),
        "isam_tx_record_update");
    errno = 0;
    check_stub(isam_record_delete(NULL, 0),
        "isam_record_delete");
    errno = 0;
    check_stub(isam_tx_record_delete(NULL, NULL, 0),
        "isam_tx_record_delete");
    errno = 0;
    check_stub(isam_cursor_open(NULL, 0, 0, NULL),
        "isam_cursor_open");
    errno = 0;
    check_stub(isam_cursor_find(NULL, NULL, 0, ISAM_EQ),
        "isam_cursor_find");
    errno = 0;
    check_stub(isam_cursor_first(NULL),
        "isam_cursor_first");
    errno = 0;
    check_stub(isam_cursor_next(NULL),
        "isam_cursor_next");
    errno = 0;
    check_stub(isam_cursor_prev(NULL),
        "isam_cursor_prev");
    errno = 0;
    check_stub(isam_cursor_get(NULL, NULL, NULL, 0, NULL),
        "isam_cursor_get");
    errno = 0;
    check_stub(isam_cursor_close(NULL),
        "isam_cursor_close");
    errno = 0;
    check_stub(isam_check(NULL),
        "isam_check");
    puts("ISAM stub smoke test: OK");
    return EXIT_SUCCESS;
}
#endif
