# X/Open ISAM interface inventory

Source for all observations below is the [July 1985 guide](README.md),
Part IV. Page references use its printed numbering. D010 (1990)
remains to be checked independently.

## Scope

Pages 1.1–1.2 describe a portable subset of RDS C-ISAM 2.10.
The guide leaves internal file layouts to implementations. It omits
the audit trail because recovery depends on those layouts. Page 2.3
also excludes explicit index flushing, unique identifier management
and decimal facilities.

For Highlander, compare observable behaviour separately from the
[Informix disk layouts](../CISAM-7.2-FORMAT.md). Absence from the
1985 inventory alone is no reason to drop a Highlander feature.

## Entry points

Page 2.2 groups 21 calls into the interface. The grouping below is
ours. An asterisk reproduces the optional marker on that page.

| Operation | Calls |
| --- | --- |
| File lifecycle | `isbuild`, `isopen`, `isclose`, `isrename`, `iserase` |
| Index management and metadata | `isaddindex`, `isdelindex`, `isindexinfo` |
| Positioning and retrieval | `isstart`, `isread` |
| Insertion | `iswrite`, `iswrcurr*` |
| Change by primary key | `isrewrite`, `isdelete` |
| Change current record | `isrewcurr`, `isdelcurr` |
| Change by record number | `isrewrec*`, `isdelrec*` |
| Locking | `islock`, `isunlock`, `isrelease` |

The introduction mentions four new functions. The available text
of the table shows three stars. Verify the scan before treating
the optional set as exhaustive.

## Insertion and the current record

Printed pages ISWRITE(ISAM).1 and ISWRCURR(ISAM).1 distinguish
two effects of a successful insertion. Both calls maintain indexes.

| Call | Reported record number (`isrecnum`) | Current record |
| --- | --- | --- |
| `iswrite` | Inserted record | Previous position preserved |
| `iswrcurr` | Inserted record | Inserted record |

This supports the distinction in the Informix 7.2 write descriptions.
The conflicting read description on 8-47 remains open under
[CIS72-CUR-001](../REQUIREMENTS.md#cis72-cur-001).

### Proposed comparison test

1. Start each run with records A and C in physical order. Position
   on A. Use a fresh file without deleted slots.
2. Append B after C. Capture the reported record number immediately,
   before a read can replace it.
3. Read current in one run and next in another. Repeat for both
   insertion variants, restoring the fixture for each run.

If reads follow the position described by the 1985 write calls,
the predicted results are A and C after ordinary insertion, B and
end of file after insertion with repositioning. These predictions
are comparison cases. The Highlander cursor decision remains open.
