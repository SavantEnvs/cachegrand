# fuzz_snapshot_load (dropped: upstream-bug)

Harness for the RDB snapshot loader, `module_redis_snapshot_load(path)` (src/module/redis/snapshot/module_redis_snapshot_load.c),
with file / memory backed stand-ins for the io_uring storage layer and the database. It builds and runs, but it
cannot finish a run: the loader calls `FATAL()` (`fatal()` in src/fatal.c raises SIGABRT) on every malformed
snapshot — an empty or truncated file (`module_redis_snapshot_load_read`, line 63), a wrong magic or version,
an unknown opcode or string encoding, a failed LZF decompression. libFuzzer's very first input, the empty file,
aborts (`crash-empty-file`), and 92% of 2500 inputs made by changing 1-6 bytes of a valid snapshot abort the same way
(84% with 1-3 bytes); no ASan or UBSan report was seen.

To build it, compile `src/module/redis/snapshot/module_redis_snapshot_load.c` with the library flags, link it
before the static library and add `-llzf`.
