/* Generate a scrape through the real Prometheus exporter for its Python test. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "prometheus-exporter.h"

int main(void)
{
	struct rist_logging_settings logging = {0};
	struct rist_prometheus_stats *stats = rist_setup_prometheus_stats(
		&logging, NULL, false, false, NULL, NULL);
	if (stats == NULL)
		return 1;

	rist_prometheus_sender_add_peer(stats, 1, 7, "rist://example", NULL, false);
	char sender_json[] =
		"{\"sender-stats\":{\"peers\":[{"
		"\"id\":7,\"cname\":\"sender-peer\",\"profile\":2,\"advanced_active\":true,"
		"\"stats\":{"
		"\"bandwidth\":5000000,\"retry_bandwidth\":120000,\"sent\":1234,"
		"\"ts_null\":12,\"retransmitted\":34,\"received\":567,\"rtt\":25,"
		"\"quality\":98,\"rtt_muted\":false,\"rtt_mute_events\":2,"
		"\"pmtu_bytes\":1400,\"pmtu_drops\":3,\"frag_active\":true,"
		"\"frag_count\":2,\"split_reactive\":false,\"pmtu_probe_state\":\"idle\""
		"}}]}}";
	rist_prometheus_parse_sender_stats(stats, 1, sender_json,
		(uint32_t)strlen(sender_json), 1);

	struct rist_stats_receiver_peer receiver_peer = {0};
	receiver_peer.peer_id = 8;
	receiver_peer.received_data = 2345;
	receiver_peer.received_bytes = 345678;
	receiver_peer.received_rtcp = 45;
	receiver_peer.sent_rtcp = 6;
	receiver_peer.rtt = 30;
	receiver_peer.avg_rtt = 28.5;
	receiver_peer.bandwidth = 6000000;
	receiver_peer.avg_bandwidth = 5500000;
	struct rist_stats_receiver_flow receiver_flow = {0};
	receiver_flow.peer_count = 1;
	receiver_flow.flow_id = 12;
	receiver_flow.cname[0] = '\0';
	receiver_flow.bandwidth = 7000000;
	receiver_flow.retry_bandwidth = 130000;
	receiver_flow.sent = 2345;
	receiver_flow.received = 3456;
	receiver_flow.missing = 12;
	receiver_flow.reordered = 4;
	receiver_flow.recovered = 8;
	receiver_flow.recovered_one_retry = 5;
	receiver_flow.lost = 3;
	receiver_flow.quality = 98;
	receiver_flow.min_inter_packet_spacing = 1000;
	receiver_flow.cur_inter_packet_spacing = 2000;
	receiver_flow.max_inter_packet_spacing = 3000;
	receiver_flow.rtt = 25;
	receiver_flow.peers = &receiver_peer;
	receiver_flow.avg_buffer_time = 50;
	receiver_flow.profile = 2;
	receiver_flow.seq_bits = 32;
	receiver_flow.advanced_active = 1;
	struct rist_stats receiver_stats = {0};
	receiver_stats.version = 1;
	receiver_stats.stats_type = RIST_STATS_RECEIVER_FLOW;
	receiver_stats.stats.receiver_flow = receiver_flow;
	char receiver_json[] =
		"{\"receiver-stats\":{\"flowinstant\":{"
		"\"stats\":{\"bitrate_rejected\":100,\"bitrate_ts_nulls\":200,"
		"\"bitrate_payload\":6800000,\"retries\":7,\"dropped_late\":2,"
		"\"dropped_full\":1,\"duplicates\":3,\"recovered_two_nacks\":2,"
		"\"recovered_three_nacks\":1,\"recovered_four_nacks\":1,"
		"\"recovered_more_nacks\":0},"
		"\"peers\":[{\"id\":8,\"url\":\"rist://receiver-peer\"}]"
		"}}}";
	receiver_stats.stats_json = receiver_json;
	receiver_stats.json_size = (uint32_t)strlen(receiver_json);
	rist_prometheus_parse_stats(stats, &receiver_stats, 2);

	rist_prometheus_stats_print(stats, stdout);
	rist_prometheus_stats_destroy(stats);
	return 0;
}
