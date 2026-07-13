#include <rte_ethdev.h>
#include <rte_hash.h>
#include <rte_hash_crc.h>

#define NB_WORKERS 2
#define FLOW_TABLE_SIZE 1024
#define RANDOM_RANGE 4
#define POOL_SIZE 8191
#define RING_SIZE 128
#define BURST_SIZE 32

uint64_t start_time;
bool running = true;
uint64_t TIMER_HZ;

struct dispatcher_arg {struct rte_ring **rings; int nb_workers;};
struct __attribute__((packed)) flow_key {uint32_t src_ip; uint32_t dst_ip; uint16_t src_port; uint16_t dst_port; uint8_t proto;};
const size_t FLOW_KEY_SIZE = sizeof(struct flow_key);
static int dispatcher_main(void *arg) {
	struct dispatcher_arg *dispatcher_arg = arg;
	struct rte_mbuf *bufs[BURST_SIZE];
    while(running) {
		int nb_rx = rte_eth_rx_burst(0, 0, bufs, BURST_SIZE);
        for (int i = 0; i < nb_rx; i++) {
            struct rte_ipv4_hdr *ip = rte_pktmbuf_mtod(bufs[i], struct rte_ipv4_hdr*);
            struct rte_udp_hdr *udp = (struct rte_udp_hdr*)(ip + 1);
            struct flow_key key = {ip->src_addr, ip->dst_addr, udp->src_port, udp->dst_port, 17};
            uint32_t hash = rte_hash_crc(&key, FLOW_KEY_SIZE, 0);
            if (rte_ring_enqueue(dispatcher_arg->rings[hash % dispatcher_arg->nb_workers], bufs[i])) rte_pktmbuf_free(bufs[i]);
        }
    }
	return 0;
}

int packet_count[NB_WORKERS] = {0};
struct flow_stats {int packet_count; int byte_count;};
struct worker_args {struct rte_ring *ring; struct rte_hash *hash_table; struct flow_stats *stats_array;};
static int worker_main(void *arg) {
	struct worker_args *args = arg;
	struct rte_mbuf *bufs[BURST_SIZE];
	while(running) {
		int nb_dequeued = rte_ring_dequeue_bulk(args->ring, (void**)bufs, BURST_SIZE, NULL);
		for (int i = 0; i < nb_dequeued; i++) {
			struct rte_ipv4_hdr *ip = rte_pktmbuf_mtod(bufs[i], struct rte_ipv4_hdr*);
			struct rte_udp_hdr *udp = (struct rte_udp_hdr*)(ip + 1);
			struct flow_key key = {ip->src_addr, ip->dst_addr, udp->src_port, udp->dst_port, 17};
			int32_t idx = rte_hash_lookup(args->hash_table, &key);
			if (idx < 0) idx = rte_hash_add_key(args->hash_table, &key);
			struct flow_stats *stats = &args->stats_array[idx];
			stats->packet_count++;
			stats->byte_count += rte_pktmbuf_pkt_len(bufs[i]);
			rte_pktmbuf_free(bufs[i]);
			packet_count[rte_lcore_id() - 2]++;
		}
	}
	return 0;
}

const size_t PKT_SIZE = sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_udp_hdr);
static void generate_packets(struct rte_mempool *mbuf_pool) {
	struct rte_mbuf *bufs[BURST_SIZE];
	while (running) {
		if (rte_pktmbuf_alloc_bulk(mbuf_pool, bufs, BURST_SIZE) == 0) {
			for (int i = 0; i < BURST_SIZE; i++) {
				struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr*)rte_pktmbuf_append(bufs[i], PKT_SIZE);
				*ip = (struct rte_ipv4_hdr){
					.next_proto_id = 17,
					.src_addr = rte_cpu_to_be_32(RTE_IPV4(192, 168, 0, rand() % RANDOM_RANGE)),
					.dst_addr = rte_cpu_to_be_32(RTE_IPV4(192, 168, 1, rand() % RANDOM_RANGE)),
				};
				struct rte_udp_hdr *udp = (struct rte_udp_hdr*)(ip + 1);
				*udp = (struct rte_udp_hdr){
					.src_port = rte_cpu_to_be_16(rand() % RANDOM_RANGE),
					.dst_port = rte_cpu_to_be_16(rand() % RANDOM_RANGE),
				};
			}
			rte_eth_tx_burst(0, 0, bufs, BURST_SIZE);
		}
		if (rte_get_timer_cycles() - start_time > 5 * TIMER_HZ) running = false;
	}
}

int main(int argc, char *argv[]) {
	rte_eal_init(argc, argv);
	struct rte_mempool *mbuf_pool = rte_pktmbuf_pool_create("", POOL_SIZE, 0, 0, RTE_MBUF_DEFAULT_BUF_SIZE, SOCKET_ID_ANY);
	rte_eth_dev_configure(0, 1, 1, &(struct rte_eth_conf){});
	rte_eth_dev_start(0);
	struct rte_ring *rings[NB_WORKERS];
	struct worker_args args[NB_WORKERS];
	for (int i = 0; i < NB_WORKERS; i++) {
		rings[i] = rte_ring_create((char[]){i}, RING_SIZE, SOCKET_ID_ANY, RING_F_SP_ENQ | RING_F_SC_DEQ);
		struct rte_hash_parameters hash_params = {
			.name = (char[]){i},
			.entries = FLOW_TABLE_SIZE,
			.key_len = FLOW_KEY_SIZE,
			.hash_func = rte_hash_crc,
		};
		struct rte_hash *hash_table = rte_hash_create(&hash_params);
		struct flow_stats *stats_array = calloc(FLOW_TABLE_SIZE, sizeof(struct flow_stats));
		args[i] = (struct worker_args){rings[i], hash_table, stats_array};
		rte_eal_remote_launch(worker_main, &args[i], i + 2);
	}
	rte_eal_remote_launch(dispatcher_main, &(struct dispatcher_arg){rings, NB_WORKERS}, 1);
	start_time = rte_get_timer_cycles();
	TIMER_HZ = rte_get_timer_hz();
	generate_packets(mbuf_pool); 
	rte_eal_mp_wait_lcore();
	uint64_t end_time = rte_get_timer_cycles();
	int total_count = 0;
	for (int i = 0; i < NB_WORKERS; i++) total_count += packet_count[i];
	printf("total time: %f seconds\n", (double)(end_time - start_time) / TIMER_HZ);
	printf("total packets processed: %d\n", total_count);
	printf("million packets per second: %f\n", (double)total_count * TIMER_HZ / (end_time - start_time) / 1000000);
	return 0;
}