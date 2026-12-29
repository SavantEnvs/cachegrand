// Fuzzes cachegrand's Redis RDB snapshot loader through its own entry point, module_redis_snapshot_load(path):
// magic/version check, opcode loop, length-encoded ints, integer / LZF-compressed strings, expire times and
// key-value strings. The io_uring storage layer and the database are replaced by the small file / memory
// backed stand-ins below (storage_open/read/close, chunk sequences, storage_db_op_set, worker_context_get);
// the loader code itself is the real one. FATAL() in the loader raises SIGABRT, which is reported as a crash.
#include <stdint.h>
#include <stdbool.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "exttypes.h"
#include "misc.h"
#include "clock.h"
#include "fiber/fiber.h"
#include "log/log.h"
#include "xalloc.h"
#include "spinlock.h"
#include "transaction.h"
#include "data_structures/hashtable/mcmp/hashtable.h"
#include "data_structures/ring_bounded_queue_spsc/ring_bounded_queue_spsc_voidptr.h"
#include "data_structures/double_linked_list/double_linked_list.h"
#include "data_structures/slots_bitmap_mpmc/slots_bitmap_mpmc.h"
#include "data_structures/queue_mpmc/queue_mpmc.h"
#include "data_structures/hashtable/spsc/hashtable_spsc.h"
#include "config.h"
#include "module/module.h"
#include "network/io/network_io_common.h"
#include "network/channel/network_channel.h"
#include "storage/io/storage_io_common.h"
#include "storage/channel/storage_channel.h"
#include "storage/db/storage_db.h"
#include "storage/storage.h"
#include "worker/worker_stats.h"
#include "worker/worker_context.h"
#include "module/redis/snapshot/module_redis_snapshot_load.h"

// ---- stand-ins for the storage layer (file backed channel) ----
static int snapshot_fd = -1;

storage_channel_t *storage_open(char *path, storage_io_common_open_flags_t flags, storage_io_common_open_mode_t mode) {
    (void)mode;
    int fd = open(path, flags);
    xalloc_free(path); // the loader hands over ownership of the path, as the real storage_open's channel keeps it
    if (fd < 0) {
        return NULL;
    }
    snapshot_fd = fd;
    return (storage_channel_t *)&snapshot_fd;
}

bool storage_read(storage_channel_t *channel, char *buffer, size_t buffer_len, off_t offset) {
    int fd = *(int *)channel;
    size_t done = 0;
    while (done < buffer_len) {
        ssize_t r = pread(fd, buffer + done, buffer_len - done, offset + (off_t)done);
        if (r <= 0) {
            return false; // short read: the real storage_read reports failure
        }
        done += (size_t)r;
    }
    return true;
}

bool storage_close(storage_channel_t *channel) {
    close(*(int *)channel);
    snapshot_fd = -1;
    return true;
}

// ---- stand-ins for the database: chunk sequences held in memory, nothing is stored ----
#define CHUNK_MAX 32768

bool storage_db_chunk_sequence_allocate(storage_db_t *db, storage_db_chunk_sequence_t *seq, size_t size) {
    (void)db;
    size_t count = size == 0 ? 1 : (size + CHUNK_MAX - 1) / CHUNK_MAX;
    if (count > UINT16_MAX) {
        return false; // storage_db_chunk_index_t is 16 bit: the real allocator refuses such a value as well
    }
    seq->count = (storage_db_chunk_index_t)count;
    seq->size = size;
    seq->sequence = calloc(count, sizeof(storage_db_chunk_info_t));
    for (size_t i = 0; i < count; i++) {
        size_t len = size - i * CHUNK_MAX > CHUNK_MAX ? CHUNK_MAX : size - i * CHUNK_MAX;
        seq->sequence[i].chunk_length = (storage_db_chunk_length_t)len;
        seq->sequence[i].memory.chunk_data = malloc(len ? len : 1);
    }
    return true;
}

storage_db_chunk_info_t *storage_db_chunk_sequence_get(storage_db_chunk_sequence_t *seq, storage_db_chunk_index_t index) {
    return index < seq->count ? &seq->sequence[index] : NULL;
}

bool storage_db_chunk_write(storage_db_t *db, storage_db_chunk_info_t *chunk_info, off_t chunk_offset, char *buffer,
        size_t buffer_length) {
    (void)db;
    if (chunk_offset < 0 || (size_t)chunk_offset + buffer_length > chunk_info->chunk_length) {
        return false;
    }
    memcpy((char *)chunk_info->memory.chunk_data + chunk_offset, buffer, buffer_length);
    return true;
}

bool storage_db_op_set(storage_db_t *db, storage_db_database_number_t database_number, transaction_t *transaction,
        char *key, size_t key_length, storage_db_entry_index_value_type_t value_type,
        storage_db_chunk_sequence_t *seq, storage_db_expiry_time_ms_t expiry_time_ms) {
    (void)db; (void)database_number; (void)transaction; (void)key; (void)key_length; (void)value_type;
    (void)expiry_time_ms;
    for (size_t i = 0; i < seq->count; i++) {
        free(seq->sequence[i].memory.chunk_data);
    }
    free(seq->sequence);
    return true;
}

static worker_context_t worker_context = { 0 };
worker_context_t *worker_context_get() {
    worker_context.db = (storage_db_t *)&worker_context; // opaque to the loader, only passed back to the stubs
    return &worker_context;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    const char *tmpdir = getenv("TMPDIR");
    char path[4096];
    snprintf(path, sizeof(path), "%s/cgrdb-XXXXXX", tmpdir ? tmpdir : "/tmp");
    int fd = mkstemp(path);
    if (fd < 0) {
        return 0;
    }
    size_t off = 0;
    while (off < size) {
        ssize_t w = write(fd, data + off, size - off);
        if (w <= 0) {
            break;
        }
        off += (size_t)w;
    }
    close(fd);

    module_redis_snapshot_load(path);
    unlink(path);
    return 0;
}
