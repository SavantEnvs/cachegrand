// Fuzzes the HTTP request path of cachegrand's Prometheus module: the nodejs http_parser driven with the
// module's own callbacks (url / header field / header value / message complete), set up by the module's own
// module_prometheus_accept_setup_http_parser and fed the way module_prometheus_process_data feeds it, i.e.
// data arriving in two network chunks (first input byte picks the split), parsing stopping on a parser error
// or once a full request was received (the point where the module would build the response, which needs a
// live network channel and is out of scope here).
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <http_parser.h>

#include "misc.h"
#include "exttypes.h"
#include "log/log.h"
#include "clock.h"
#include "spinlock.h"
#include "transaction.h"
#include "data_structures/double_linked_list/double_linked_list.h"
#include "data_structures/hashtable/spsc/hashtable_spsc.h"
#include "data_structures/ring_bounded_queue_spsc/ring_bounded_queue_spsc_voidptr.h"
#include "data_structures/ring_bounded_queue_spsc/ring_bounded_queue_spsc_uint128.h"
#include "data_structures/slots_bitmap_mpmc/slots_bitmap_mpmc.h"
#include "data_structures/hashtable/mcmp/hashtable.h"
#include "data_structures/queue_mpmc/queue_mpmc.h"
#include "config.h"
#include "network/io/network_io_common.h"
#include "network/channel/network_channel.h"
#include "module/prometheus/module_prometheus.h"

void module_prometheus_client_new(module_prometheus_client_t *module_prometheus_client);
void module_prometheus_client_cleanup(module_prometheus_client_t *module_prometheus_client);
void module_prometheus_accept_setup_http_parser(module_prometheus_client_t *module_prometheus_client);

// Returns false when the module would drop the connection (parse error or request complete).
static bool feed(module_prometheus_client_t *client, const uint8_t *data, size_t len) {
    if (len == 0) {
        return true;
    }
    // Exact-size heap buffer so ASan sees any read past the end the parser was told about.
    char *buf = (char *)malloc(len);
    if (!buf) {
        return false;
    }
    memcpy(buf, data, len);
    http_parser_execute(&client->http_parser, &client->http_parser_settings, buf, len);
    free(buf);

    return client->http_parser.http_errno == 0 && !client->http_request_data.request_received;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) {
        return -1;
    }
    size_t body = size - 1;
    size_t split = (size_t)data[0] % (body + 1);

    module_prometheus_client_t client;
    memset(&client, 0, sizeof(client));
    module_prometheus_client_new(&client);
    module_prometheus_accept_setup_http_parser(&client);

    if (feed(&client, data + 1, split)) {
        feed(&client, data + 1 + split, body - split);
    }

    module_prometheus_client_cleanup(&client);
    return 0;
}
