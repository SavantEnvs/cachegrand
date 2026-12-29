// Fuzzes cachegrand's Redis protocol reader (RESP arrays / bulk strings and inline commands) the way
// module_redis_connection.c drives it: a fresh reader context per command, data arriving in two network
// chunks (the first input byte picks where the stream is split), unconsumed bytes kept for the next read.
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "misc.h"
#include "protocol/redis/protocol_redis.h"
#include "protocol/redis/protocol_redis_reader.h"

typedef struct {
    protocol_redis_reader_context_t ctx;
    char *pending;
    size_t pending_len;
    uint64_t ops_seen;
} reader_state_t;

static void feed(reader_state_t *st, const uint8_t *chunk, size_t chunk_len) {
    size_t len = st->pending_len + chunk_len;
    if (len == 0) {
        return;
    }
    // Exact-size heap buffer so ASan sees any read past the end the caller reported.
    char *buf = (char *)malloc(len);
    if (!buf) {
        return;
    }
    if (st->pending_len) {
        memcpy(buf, st->pending, st->pending_len);
    }
    if (chunk_len) {
        memcpy(buf + st->pending_len, chunk, chunk_len);
    }
    free(st->pending);
    st->pending = NULL;
    st->pending_len = 0;

    size_t offset = 0;
    protocol_redis_reader_op_t ops[8] = {0};
    while (offset < len) {
        int32_t found = protocol_redis_reader_read(
                buf + offset, len - offset, &st->ctx, ops, sizeof(ops) / sizeof(ops[0]));
        if (found <= 0) {
            break;
        }
        st->ops_seen += (uint64_t)found;
        for (int32_t i = 0; i < found; i++) {
            offset += (size_t)ops[i].data_read_len;
        }
        if (st->ctx.state == PROTOCOL_REDIS_READER_STATE_COMMAND_PARSED) {
            break;
        }
    }

    if (offset < len && st->ctx.error == 0) {
        st->pending_len = len - offset;
        st->pending = (char *)malloc(st->pending_len);
        if (st->pending) {
            memcpy(st->pending, buf + offset, st->pending_len);
        } else {
            st->pending_len = 0;
        }
    }
    free(buf);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) {
        return -1;
    }
    size_t body = size - 1;
    size_t split = (size_t)data[0] % (body + 1);

    reader_state_t st;
    memset(&st, 0, sizeof(st));
    protocol_redis_reader_context_reset(&st.ctx);

    feed(&st, data + 1, split);
    if (st.ctx.error == 0 && st.ctx.state != PROTOCOL_REDIS_READER_STATE_COMMAND_PARSED) {
        feed(&st, data + 1 + split, body - split);
    }

    free(st.pending);
    return 0;
}
