# ISAM performance baseline

## 0036 · Fixed-length records before indexes and transactions

The maintainer ran patch 0035 on 2026-12-22. This single run records
the initial cost of fixed-length CRUD and physical traversal. Defer
optimization until B+ indexes and transactions are in place. Retain
this workload for comparison alongside indexed and transactional runs.

```sh
make -s benchmark BENCH_RECORDS=100000
```

GCC 16.2.1 20261029 (Red Hat 16.2.1-3), release, one thread, buffered
I/O, no explicit fsync or cache eviction. CPU, storage, filesystem and
system load were not reported. No crash durability or commit latency
is measured. See [MANIFEST.md](MANIFEST.md) for the workload.

Each size starts with a fresh file pair. Random gets sample with
replacement. Delete empties the file and reuse fills it again.
All four bcheck runs passed after reuse. The scan phases then delete
progressively more slots. Compare elapsed time for a full traversal
and rate per live record separately. A scan at 90% holes still checks
100,000 slots but returns only 10,000 records.

MiB/s uses logical payload bytes. In particular, bcheck reads live
slot state without reading the live payload. Its rate includes process
startup and exit. File lengths below are logical bytes after reuse.
Times and rates retain the original precision.

### 64 bytes per record

`.dat` 6500128 bytes · `.idx` 811008 bytes

| Operation | Initial holes (%) | Count | ms | ops/s | MiB/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| append | 0 | 100000 | 881.123 | 113492 | 6.93 |
| get | 0 | 100000 | 210.746 | 474505 | 28.96 |
| random | 0 | 100000 | 221.216 | 452047 | 27.59 |
| update | 0 | 100000 | 405.368 | 246689 | 15.06 |
| delete | 0 | 100000 | 1709.117 | 58510 | 3.57 |
| reuse | 100 | 100000 | 2541.496 | 39347 | 2.40 |
| bcheck | 0 | 100000 | 75.322 | 1327627 | 81.03 |
| asc | 0 | 100000 | 360.471 | 277415 | 16.93 |
| desc | 0 | 100000 | 360.307 | 277541 | 16.94 |
| asc | 25 | 75000 | 286.742 | 261559 | 15.96 |
| desc | 25 | 75000 | 287.275 | 261074 | 15.93 |
| asc | 50 | 50000 | 211.869 | 235994 | 14.40 |
| desc | 50 | 50000 | 216.154 | 231317 | 14.12 |
| asc | 90 | 10000 | 98.389 | 101637 | 6.20 |
| desc | 90 | 10000 | 97.712 | 102342 | 6.25 |

### 256 bytes per record

`.dat` 25700128 bytes · `.idx` 811008 bytes

| Operation | Initial holes (%) | Count | ms | ops/s | MiB/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| append | 0 | 100000 | 890.249 | 112328 | 27.42 |
| get | 0 | 100000 | 214.858 | 465423 | 113.63 |
| random | 0 | 100000 | 232.885 | 429396 | 104.83 |
| update | 0 | 100000 | 409.281 | 244331 | 59.65 |
| delete | 0 | 100000 | 1727.355 | 57892 | 14.13 |
| reuse | 100 | 100000 | 2535.756 | 39436 | 9.63 |
| bcheck | 0 | 100000 | 89.287 | 1119988 | 273.43 |
| asc | 0 | 100000 | 359.241 | 278364 | 67.96 |
| desc | 0 | 100000 | 355.512 | 281284 | 68.67 |
| asc | 25 | 75000 | 283.326 | 264712 | 64.63 |
| desc | 25 | 75000 | 284.985 | 263172 | 64.25 |
| asc | 50 | 50000 | 214.412 | 233196 | 56.93 |
| desc | 50 | 50000 | 214.590 | 233003 | 56.89 |
| asc | 90 | 10000 | 105.049 | 95194 | 23.24 |
| desc | 90 | 10000 | 104.875 | 95351 | 23.28 |

### 1024 bytes per record

`.dat` 102500128 bytes · `.idx` 811008 bytes

| Operation | Initial holes (%) | Count | ms | ops/s | MiB/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| append | 0 | 100000 | 937.757 | 106637 | 104.14 |
| get | 0 | 100000 | 221.803 | 450851 | 440.28 |
| random | 0 | 100000 | 247.194 | 404540 | 395.06 |
| update | 0 | 100000 | 439.306 | 227632 | 222.30 |
| delete | 0 | 100000 | 1729.975 | 57804 | 56.45 |
| reuse | 100 | 100000 | 2558.496 | 39085 | 38.17 |
| bcheck | 0 | 100000 | 91.501 | 1092887 | 1067.27 |
| asc | 0 | 100000 | 369.140 | 270900 | 264.55 |
| desc | 0 | 100000 | 373.724 | 267577 | 261.31 |
| asc | 25 | 75000 | 292.221 | 256655 | 250.64 |
| desc | 25 | 75000 | 300.072 | 249940 | 244.08 |
| asc | 50 | 50000 | 222.164 | 225059 | 219.78 |
| desc | 50 | 50000 | 227.696 | 219591 | 214.44 |
| asc | 90 | 10000 | 110.089 | 90835 | 88.71 |
| desc | 90 | 10000 | 109.617 | 91226 | 89.09 |

### 4096 bytes per record

`.dat` 409700128 bytes · `.idx` 811008 bytes

| Operation | Initial holes (%) | Count | ms | ops/s | MiB/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| append | 0 | 100000 | 1240.873 | 80588 | 314.80 |
| get | 0 | 100000 | 252.122 | 396633 | 1549.35 |
| random | 0 | 100000 | 320.762 | 311758 | 1217.80 |
| update | 0 | 100000 | 594.187 | 168297 | 657.41 |
| delete | 0 | 100000 | 1921.069 | 52054 | 203.34 |
| reuse | 100 | 100000 | 2795.607 | 35770 | 139.73 |
| bcheck | 0 | 100000 | 92.718 | 1078539 | 4213.04 |
| asc | 0 | 100000 | 401.765 | 248901 | 972.27 |
| desc | 0 | 100000 | 412.880 | 242201 | 946.10 |
| asc | 25 | 75000 | 326.693 | 229573 | 896.77 |
| desc | 25 | 75000 | 348.926 | 214945 | 839.63 |
| asc | 50 | 50000 | 258.243 | 193616 | 756.31 |
| desc | 50 | 50000 | 265.410 | 188388 | 735.89 |
| asc | 90 | 10000 | 122.254 | 81797 | 319.52 |
| desc | 90 | 10000 | 129.310 | 77334 | 302.09 |
