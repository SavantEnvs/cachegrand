// Link stubs for fuzz_http_request. The harness drives only the Prometheus module's http_parser callbacks; the
// object that holds them (module_prometheus.c) also references the network / storage / worker / sentry / TLS layers
// (excluded from this build, they need io_uring, fibers and a live worker). None of these is reachable from the
// harness, so each aborts loudly if that ever changes.
#include <stdlib.h>

#define UNREACHABLE_STUB(name) void name(void) { abort(); }
UNREACHABLE_STUB(network_buffer_has_enough_space)
UNREACHABLE_STUB(network_buffer_needs_rewind)
UNREACHABLE_STUB(network_buffer_rewind)
UNREACHABLE_STUB(network_flush_send_buffer)
UNREACHABLE_STUB(network_receive)
UNREACHABLE_STUB(network_send_buffered)
UNREACHABLE_STUB(network_should_flush_send_buffer)
UNREACHABLE_STUB(network_tls_is_ulp_tls_supported_internal)
UNREACHABLE_STUB(network_tls_max_version_to_string)
UNREACHABLE_STUB(network_tls_mbedtls_get_all_cipher_suites_info)
UNREACHABLE_STUB(network_tls_mbedtls_version)
UNREACHABLE_STUB(network_tls_min_version_to_string)
UNREACHABLE_STUB(sentry_support_init)
UNREACHABLE_STUB(sentry_support_shutdown)
UNREACHABLE_STUB(storage_db_close)
UNREACHABLE_STUB(storage_db_config_free)
UNREACHABLE_STUB(storage_db_config_new)
UNREACHABLE_STUB(storage_db_counters_sum_global)
UNREACHABLE_STUB(storage_db_free)
UNREACHABLE_STUB(storage_db_new)
UNREACHABLE_STUB(worker_setup_context)
UNREACHABLE_STUB(worker_stats_aggregate)
UNREACHABLE_STUB(worker_stats_get_shared_by_index)
UNREACHABLE_STUB(worker_thread_func)
UNREACHABLE_STUB(worker_wait_running)
