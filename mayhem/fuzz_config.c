// Fuzzes cachegrand's YAML configuration loader (config_load: libcyaml/libyaml parse, schema
// validation, string-value processing incl. the time / size / percent string parsers, post-load validation).
#include <stdint.h>
#include <stdbool.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "exttypes.h"
#include "misc.h"
#include "spinlock.h"
#include "transaction.h"
#include "data_structures/double_linked_list/double_linked_list.h"
#include "data_structures/queue_mpmc/queue_mpmc.h"
#include "module/module.h"
#include "network/io/network_io_common.h"
#include "data_structures/hashtable/mcmp/hashtable.h"
#include "config.h"
#include "log/log.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    const char *tmpdir = getenv("TMPDIR");
    char path[4096];
    snprintf(path, sizeof(path), "%s/cgcfg-XXXXXX", tmpdir ? tmpdir : "/tmp");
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

    config_t *config = config_load(path);
    if (config) {
        config_free(config);
    }
    unlink(path);

    return 0;
}
