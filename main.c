#include <rte_ethdev.h>
#include <rte_hash.h>
#include <rte_hash_crc.h>

struct dispatcher_args {struct rte_ring **rings; unsigned nb_workers;};
struct __attribute__((packed)) flow_key {uint32_t src_ip; uint32_t dst_ip; uint16_t src_port; uint16_t dst_port; uint8_t proto;};
static int dispatcher_main(void *arg) {
	struct dispatcher_args *args = arg;
	struct rte_mbuf *bufs[1];
	while(true) if (rte_eth_rx_burst(0, 0, bufs, 1)) {
		struct rte_ipv4_hdr *ip = rte_pktmbuf_mtod(bufs[0], struct rte_ipv4_hdr*);
		struct rte_udp_hdr *udp = (struct rte_udp_hdr*)(ip + 1);
		struct flow_key key = {ip->src_addr, ip->dst_addr, udp->src_port, udp->dst_port, 17};
		uint32_t hash = rte_hash_crc(&key, sizeof(key), 0);
		if (rte_ring_enqueue(args->rings[hash % args->nb_workers], bufs[0])) rte_pktmbuf_free(bufs[0]);
		printf("Packet hash %u\n", hash);
	}
	return 0;
}

struct worker_args {struct rte_ring *ring; struct rte_hash *hash_table;};
struct flow_stats {uint64_t packet_count; uint64_t byte_count;};
static int worker_main(void *arg) {
	struct worker_args *args = arg;
	struct rte_mbuf *bufs[1];
	while(true) if (rte_ring_dequeue(args->ring, (void**)bufs) == 0) {
		struct rte_ipv4_hdr *ip = rte_pktmbuf_mtod(bufs[0], struct rte_ipv4_hdr*);
		struct rte_udp_hdr *udp = (struct rte_udp_hdr*)(ip + 1);
		struct flow_key key = {ip->src_addr, ip->dst_addr, udp->src_port, udp->dst_port, 17};
		struct flow_stats *stats = NULL;
		if (rte_hash_lookup_data(args->hash_table, &key, (void**)&stats) < 0) {
			stats = malloc(sizeof(struct flow_stats));
			*stats = (struct flow_stats){0, 0};
			rte_hash_add_key_data(args->hash_table, &key, stats);
		}
		stats->packet_count++;
		stats->byte_count += rte_pktmbuf_pkt_len(bufs[0]);
		rte_pktmbuf_free(bufs[0]);
		printf("Worker %d flow table size: %u\n", rte_lcore_id() - 2, rte_hash_count(args->hash_table));
	}
	return 0;
}

#define RANDOM_IP_ADDR RTE_IPV4(rand() % 256, rand() % 256, rand() % 256, rand() % 256)
const unsigned PKT_SIZE = sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_udp_hdr);
static void generate_packets(struct rte_mempool *mbuf_pool) {
	struct rte_mbuf *bufs[1];
	while (true) {
		struct rte_mbuf *mbuf = rte_pktmbuf_alloc(mbuf_pool);
		if (mbuf) {
			bufs[0] = mbuf;
			struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr*)rte_pktmbuf_append(mbuf, PKT_SIZE);
			*ip = (struct rte_ipv4_hdr){
				.next_proto_id = 17,
				.src_addr = rte_cpu_to_be_32(RANDOM_IP_ADDR),
				.dst_addr = rte_cpu_to_be_32(RANDOM_IP_ADDR),
			};
			struct rte_udp_hdr *udp = (struct rte_udp_hdr*)(ip + 1);
			*udp = (struct rte_udp_hdr){
				.src_port = rte_cpu_to_be_16(rand() % 65536),
				.dst_port = rte_cpu_to_be_16(rand() % 65536),
			};
			rte_eth_tx_burst(0, 0, bufs, 1);
		}
	}
}

int main(int argc, char *argv[]) {
	rte_eal_init(argc, argv);
	struct rte_mempool *mbuf_pool = rte_pktmbuf_pool_create("", 1023, 0, 0, RTE_MBUF_DEFAULT_BUF_SIZE, SOCKET_ID_ANY);
	rte_eth_dev_configure(0, 1, 1, &(struct rte_eth_conf){});
	rte_eth_dev_start(0);
	unsigned nb_workers = rte_lcore_count() - 2;
	struct rte_ring *rings[nb_workers];
	struct worker_args args[nb_workers];
	for (int i = 0; i < nb_workers; i++) {
		rings[i] = rte_ring_create((char[]){i}, 2, SOCKET_ID_ANY, RING_F_SP_ENQ | RING_F_SC_DEQ);
		struct rte_hash_parameters hash_params = {
			.name = (char[]){i},
			.entries = 1024,
			.key_len = sizeof(struct flow_key),
			.socket_id = SOCKET_ID_ANY,
			.hash_func = rte_hash_crc,
		};
		struct rte_hash *hash_table = rte_hash_create(&hash_params);
		args[i] = (struct worker_args){rings[i], hash_table};
		rte_eal_remote_launch(worker_main, &args[i], i + 2);
	}
	rte_eal_remote_launch(dispatcher_main, &(struct dispatcher_args){rings, nb_workers}, 1);
	generate_packets(mbuf_pool);
	return 0;
}