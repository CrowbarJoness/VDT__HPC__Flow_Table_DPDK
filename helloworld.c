#include <stdio.h>
#include <rte_launch.h>
#include <rte_eal.h>
#include <rte_lcore.h>

static int lcore_hello(void *arg) {
	unsigned lcore_id = rte_lcore_id();
	printf("hello from core %u\n", lcore_id);
	return 0;
}

int main(int argc, char **argv) {
	unsigned lcore_id;
	rte_eal_init(argc, argv);
	RTE_LCORE_FOREACH_WORKER(lcore_id) {
		rte_eal_remote_launch(lcore_hello, NULL, lcore_id);
	}
	lcore_hello(NULL);
	return 0;
}