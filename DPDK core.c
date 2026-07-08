#include <rte_ethdev.h>

struct dispatcher_args {struct rte_ring **rings; unsigned nb_workers;};
static int dispatcher_main(void *arg) {
	struct dispatcher_args *args = arg;
	struct rte_mbuf *bufs[1];
	while(true) if (rte_eth_rx_burst(0, 0, bufs, 1)) { // Polling
		int val = *rte_pktmbuf_mtod(bufs[0], int*);
		if (rte_ring_enqueue(args->rings[val % args->nb_workers], bufs[0])) rte_pktmbuf_free(bufs[0]);
	}
	return 0;
}

static int worker_main(void *arg) {
	struct rte_mbuf *bufs[1];
	while(true) if (rte_ring_dequeue(arg, (void**)bufs) == 0) { // Polling
		int val = *rte_pktmbuf_mtod(bufs[0], int*);
		printf("Worker %u receives packet %d\n", rte_lcore_id() - 2, val);
		rte_pktmbuf_free(bufs[0]);
	}
	return 0;
}

static void generate_packets(struct rte_mempool *mbuf_pool) {
	struct rte_mbuf *bufs[1];
	while (true) {
		struct rte_mbuf *mbuf = rte_pktmbuf_alloc(mbuf_pool);
		if (mbuf) {
			bufs[0] = mbuf;
			*rte_pktmbuf_append(mbuf, sizeof(int)) = rand() % 100;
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
	for (int i = 0; i < nb_workers; i++) {
		rings[i] = rte_ring_create((char[]){i}, 2, SOCKET_ID_ANY, RING_F_SP_ENQ | RING_F_SC_DEQ);
		rte_eal_remote_launch(worker_main, rings[i], i + 2);
	}
	rte_eal_remote_launch(dispatcher_main, &(struct dispatcher_args){rings, nb_workers}, 1);
	generate_packets(mbuf_pool);
	return 0;
}