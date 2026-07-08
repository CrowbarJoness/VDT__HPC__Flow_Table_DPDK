#include <stdio.h>
#include <stdint.h>
#include <rte_eal.h>
#include <rte_ethdev.h>
#include <rte_mbuf.h>
#include <rte_ether.h>
#include <rte_ip.h>
#include <rte_arp.h>

static void port_init() {
	rte_eth_dev_configure(0, 1, 1, &(struct rte_eth_conf){});
	rte_eth_dev_start(0);
}

static void print_packet_info(struct rte_mbuf *mbuf) {
    struct rte_ether_hdr *eth_hdr = rte_pktmbuf_mtod(mbuf, struct rte_ether_hdr *);
    uint16_t eth_type = rte_be_to_cpu_16(eth_hdr->ether_type);

    switch (eth_type) {
        case RTE_ETHER_TYPE_IPV4: {
            struct rte_ipv4_hdr *ip_hdr = (struct rte_ipv4_hdr *)(eth_hdr + 1);
            uint32_t src = rte_be_to_cpu_32(ip_hdr->src_addr);
            uint32_t dst = rte_be_to_cpu_32(ip_hdr->dst_addr);

            printf("[IPv4] Src IP: %u.%u.%u.%u -> Dst IP: %u.%u.%u.%u | Protocol: %u\n",
                   (src >> 24) & 0xFF, (src >> 16) & 0xFF, (src >> 8) & 0xFF, src & 0xFF,
                   (dst >> 24) & 0xFF, (dst >> 16) & 0xFF, (dst >> 8) & 0xFF, dst & 0xFF,
                   ip_hdr->next_proto_id);
            break;
        }

        case RTE_ETHER_TYPE_ARP: {
            struct rte_arp_hdr *arp_hdr = (struct rte_arp_hdr *)(eth_hdr + 1);
            uint16_t op = rte_be_to_cpu_16(arp_hdr->arp_opcode);
            uint32_t arp_sip = rte_be_to_cpu_32(arp_hdr->arp_data.arp_sip);
            uint32_t arp_tip = rte_be_to_cpu_32(arp_hdr->arp_data.arp_tip);

            printf("[ARP] Opcode: %s (%u) | Sender IP: %u.%u.%u.%u -> Target IP: %u.%u.%u.%u\n",
                   (op == RTE_ARP_OP_REQUEST) ? "REQUEST" : (op == RTE_ARP_OP_REPLY) ? "REPLY" : "UNKNOWN",
				   op,
                   (arp_sip >> 24) & 0xFF, (arp_sip >> 16) & 0xFF, (arp_sip >> 8) & 0xFF, arp_sip & 0xFF,
                   (arp_tip >> 24) & 0xFF, (arp_tip >> 16) & 0xFF, (arp_tip >> 8) & 0xFF, arp_tip & 0xFF);
            break;
        }

        default:
            break;
    }
}

static void lcore_main(void) {
	const unsigned BURST_SIZE = 32;
	struct rte_mbuf *bufs[BURST_SIZE];
	while(true) {
        unsigned nb_rx = rte_eth_rx_burst(0, 0, bufs, BURST_SIZE);
		for (unsigned i = 0; i < nb_rx; i++) {
			print_packet_info(bufs[i]);
			rte_pktmbuf_free(bufs[i]);
		}
	}
}

static void send_fake_packet(struct rte_mempool *mbuf_pool) {
	struct rte_mbuf *mbuf = rte_pktmbuf_alloc(mbuf_pool);
    
	struct rte_ether_hdr *eth_hdr = (struct rte_ether_hdr *)
		rte_pktmbuf_append(mbuf, sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr));
	eth_hdr->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);

	struct rte_ipv4_hdr *ip_hdr = (struct rte_ipv4_hdr *)(eth_hdr + 1);
	ip_hdr->next_proto_id = 1;
	ip_hdr->src_addr = rte_cpu_to_be_32(RTE_IPV4(10, 0, 0, 1));
	ip_hdr->dst_addr = rte_cpu_to_be_32(RTE_IPV4(10, 0, 0, 2));

	struct rte_mbuf *bufs[1] = {mbuf};
	rte_eth_tx_burst(0, 0, bufs, 1);
}

int main(int argc, char *argv[]) {
	rte_eal_init(argc, argv);
	struct rte_mempool *mbuf_pool = rte_pktmbuf_pool_create("", 8191, 0, 0, RTE_MBUF_DEFAULT_BUF_SIZE, SOCKET_ID_ANY);
	port_init();
    for (int i = 0; i < 10; i++) send_fake_packet(mbuf_pool);
	lcore_main();
	return 0;
}