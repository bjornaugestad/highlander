# Beep schema invariants

The persistent record layouts are in `common/beep_*_internal.h`.
The primary databases, unique indexes, sequences, secondary indexes
and foreign associations are defined in `beepdbd/bdb_server.c`.
`beep_db.h` includes the internal record definitions. Public callers
use the individual ADT headers and the typed cbuf representation.

## Foreign keys and deletion

All indexed foreign keys must refer to existing primary keys. Optional
references use zero and are omitted from the corresponding index.
`DB_FOREIGN_ABORT` implements RESTRICT; `DB_FOREIGN_CASCADE` is used
only for independent leaf records (subscriptions, moderator roles,
blocked-user relations, saved content, ignored users, notifications,
and rules). All deletes must run in explicit transactions. If any
part of a delete fails, abort the entire transaction.

Do not treat deletion of a User as deletion of their contributions.
Content and history require an explicit policy chosen by beepd.
Anonymizing, removing or reassigning references must occur before
physical deletion. Do not silently erase recommendation ancestry.
Any administrative exception to immutable recommendation ancestry
must preserve the integrity of the remaining graph.

BDB foreign associations do not replace validation of existing
records. Before accepting data imported from an older schema, verify
its foreign keys and counters against the primary records. No record
layout or wire protocol change is required by these associations.

## Cross-record invariants for the CRUD implementation

- Primary keys in records match the actual BDB keys. Sequence IDs
  are positive and immutable; zero is reserved for absent references.
- A comment's parent belongs to the same post. Parent and message
  chains must not contain cycles. The recommender must predate the
  recommended account; enforce this by the creation operation, not
  by comparing wall-clock timestamps.
- Report sub_id matches the target post's sub. Resolved reports have
  coherent resolver, resolution and timestamp fields.
- Moderations and metamoderations use their unique pair indexes.
  Vote and moderation records are independent.
- Each stored PostVote/CommentVote has exactly one positive component:
  (upvotes, downvotes) is (1,0) or (0,1). A missing pair is neutral.
  Target counters equal the sum of its votes; User vote counters equal
  the sums over content authored by that User, separated by target
  type. Set preserves the creation time of an existing vote; delete
  removes the row. Target/voter deletion is restrictive. The known
  user_add initial-statistics exception is tracked in TODO.md.
- Adding, replacing or deleting a vote, moderation or metamoderation
  updates affected counters and consumes/refunds moderation points
  as appropriate in one transaction.
- Creating, deleting or reassigning a post/comment updates the
  corresponding User counters in the same transaction.
- A PostTag insertion/deletion updates Tag.posts in that transaction.
- A Media insertion/deletion updates MediaBlob.references. A PostMedia
  or CommentMedia insertion/deletion updates Media.references in the
  same transaction. Both attachment kinds use their composite keys.
- FK existence alone does not enforce ownership, role permissions or
  publication status. Those are checked by application operations,
  with transactional preconditions where races matter.

## Local media storage (implementation contract)

MediaBlob describes shared, local, content-addressed bytes. Media is
an individual upload with its own owner and display filename. Neither
an uploaded filename nor a remote URL determines a filesystem path.
Compute SHA-256 from the actual bytes and enforce its unique index.
A blob can be attached to many uploads and an upload to many posts or
comments. No automatic cascade may bypass the reference counters.

File publication and BDB commits are distinct operations. Stage writes,
verify them, and publish atomically within the local filesystem. Do
not make a blob publicly readable until the file exists and the DB
publication state permits it. Reconcile interrupted operations and
orphaned files after restart. Garbage collection must coordinate with
new references and respect quarantine, evidence retention and lawful
handling requirements; zero references alone is not sufficient.

MediaScan and MediaReview contain analysis and review history.
Independent workers can find pending blobs through the status index.
Make scan results distinguishable by model/version, and coordinate
claims and retries before multiple workers process the same job.
A scan result is not by itself a publication decision. Any suspected
illegal material requires restricted access and appropriate reporting
and handling procedures; it must never be exposed to ordinary users.

## Trust and moderation

Keep recommendation ancestry and invitation restrictions in User.
The recommender index permits walking the graph. Background analysis
may flag suspicious activity, but a recommendation is not proof of
misconduct. Blocking, review and appeals are application-level policy,
not implicit side effects of a database delete.

## Test scope

`make check-beep` runs the foreign-key test in its own disposable
BDB environment, then runs the existing client/server tests against
another disposable environment. The FK test deliberately bypasses
client validation to exercise native constraints and transaction aborts.
