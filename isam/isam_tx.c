#include "isam.h"
#include <assert.h>
#include <errno.h>

status_t isam_tx_begin(
    struct isam_env *env,
    uint32_t mode,
    struct isam_txn **out_txn)
{
    assert(env != NULL);
    assert(mode == ISAM_TXN_READ || mode == ISAM_TXN_WRITE);
    assert(out_txn != NULL);

    (void)env;
    (void)mode;
    (void)out_txn;
    return fail(ENOSYS);
}

status_t isam_tx_commit(struct isam_txn *txn)
{
    assert(txn != NULL);

    (void)txn;
    return fail(ENOSYS);
}

status_t isam_tx_rollback(struct isam_txn *txn)
{
    assert(txn != NULL);

    (void)txn;
    return fail(ENOSYS);
}

status_t isam_tx_record_insert(
    struct isam_txn *txn,
    struct isam_file *file,
    const void *src,
    size_t srclen,
    uint64_t *out_record_id)
{
    assert(txn != NULL);
    assert(file != NULL);
    assert(src != NULL);
    assert(out_record_id != NULL);

    (void)txn;
    (void)file;
    (void)src;
    (void)srclen;
    (void)out_record_id;
    return fail(ENOSYS);
}

status_t isam_tx_record_get(
    struct isam_txn *txn,
    struct isam_file *file,
    uint64_t record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len)
{
    assert(txn != NULL);
    assert(file != NULL);
    assert(dest != NULL);
    assert(out_record_len != NULL);

    (void)txn;
    (void)file;
    (void)record_id;
    (void)dest;
    (void)destsize;
    (void)out_record_len;
    return fail(ENOSYS);
}

status_t isam_tx_record_update(
    struct isam_txn *txn,
    struct isam_file *file,
    uint64_t record_id,
    const void *src,
    size_t srclen)
{
    assert(txn != NULL);
    assert(file != NULL);
    assert(src != NULL);

    (void)txn;
    (void)file;
    (void)record_id;
    (void)src;
    (void)srclen;
    return fail(ENOSYS);
}

status_t isam_tx_record_delete(
    struct isam_txn *txn,
    struct isam_file *file,
    uint64_t record_id)
{
    assert(txn != NULL);
    assert(file != NULL);

    (void)txn;
    (void)file;
    (void)record_id;
    return fail(ENOSYS);
}
