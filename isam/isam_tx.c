#include "isam.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <assert.h>
#include <errno.h>

status_t isam_tx_begin(
    struct isam_env *p,
    enum isam_tx_mode mode,
    struct isam_txn **out_txn)
{
    assert(p != NULL);
    assert(mode == ISAM_TXN_READ || mode == ISAM_TXN_WRITE);
    assert(out_txn != NULL);

    (void)mode;
    (void)out_txn;
    isam_env_clear_error(p);
    return fail(ENOSYS);
}

status_t isam_tx_commit(struct isam_txn *p)
{
    assert(p != NULL);

    (void)p;
    return fail(ENOSYS);
}

status_t isam_tx_rollback(struct isam_txn *p)
{
    assert(p != NULL);

    (void)p;
    return fail(ENOSYS);
}

status_t isam_tx_record_insert(
    struct isam_txn *p,
    struct isam_file *file,
    const void *src,
    uint64_t *out_record_id)
{
    assert(p != NULL);
    assert(file != NULL);
    assert(src != NULL);
    assert(out_record_id != NULL);

    (void)p;
    (void)src;
    (void)out_record_id;
    if (file->env != NULL)
        isam_env_clear_error(file->env);

    return fail(ENOSYS);
}

status_t isam_tx_record_get(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id,
    void *dest)
{
    assert(p != NULL);
    assert(file != NULL);
    assert(dest != NULL);

    (void)p;
    (void)record_id;
    (void)dest;
    if (file->env != NULL)
        isam_env_clear_error(file->env);

    return fail(ENOSYS);
}

status_t isam_tx_record_update(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id,
    const void *src)
{
    assert(p != NULL);
    assert(file != NULL);
    assert(src != NULL);

    (void)p;
    (void)record_id;
    (void)src;
    if (file->env != NULL)
        isam_env_clear_error(file->env);

    return fail(ENOSYS);
}

status_t isam_tx_record_delete(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id)
{
    assert(p != NULL);
    assert(file != NULL);

    (void)p;
    (void)record_id;
    if (file->env != NULL)
        isam_env_clear_error(file->env);

    return fail(ENOSYS);
}
