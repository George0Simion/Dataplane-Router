#include "protocols.h"
#include "queue.h"
#include "lib.h"
#include <arpa/inet.h>
#include <string.h>

#define MAX_RTABLE_ENTRIES 100000

struct trie_node {
	struct route_table_entry *rte;
	struct trie_node *children[2];
};

struct trie_node *create_trie_node() {
	struct trie_node *node = calloc(1, sizeof(struct trie_node));
	node->children[0] = NULL;
	node->children[1] = NULL;
	return node;
}

void trie_insert(struct trie_node **root, struct route_table_entry *rte) {
	if (*root == NULL) {
		*root = create_trie_node();
	}
	struct trie_node *node = *root;

	uint32_t prefix = ntohl(rte->prefix);
	uint32_t mask = ntohl(rte->mask);

	for (int i = 31; i >= 0; i--) {
		int bit = (prefix >> i) & 1;
		if (node->children[bit] == NULL) {
			node->children[bit] = create_trie_node();
		}
		node = node->children[bit];
		if ((mask & (1 << i)) == 0) {
			break;
		}
	}

	node->rte = rte;
}

struct route_table_entry *trie_search(struct trie_node *root, uint32_t ip) {
	struct trie_node *node = root;
	struct route_table_entry *best_rte = NULL;

	for (int i = 31; i >= 0; i--) {
		int bit = (ip >> i) & 1;
		if (node->children[bit] == NULL) {
			break;
		}
		node = node->children[bit];
		if (node->rte != NULL) {
			best_rte = node->rte;
		}
	}

	return best_rte;
}

void create_icmp(char *buf, uint8_t type, uint8_t code, struct ether_hdr *curr) {
	/* create the ethernet header */
	struct ether_hdr *eth = (struct ether_hdr *)buf;
	eth->ethr_type = htons(0x0800);
	memcpy(eth->ethr_dhost, curr->ethr_shost, 6);
	memcpy(eth->ethr_shost, curr->ethr_dhost, 6);

	/* current ip header */
	struct ip_hdr *ip_pkt = (struct ip_hdr *)((char*)curr + sizeof(struct ether_hdr));

	/* create the IP header */
	struct ip_hdr *ip = (struct ip_hdr *)((char *)eth + sizeof(struct ether_hdr));
	ip->ihl = ip_pkt->ihl;
	ip->ver = ip_pkt->ver;
	ip->tos = ip_pkt->tos;
	ip->tot_len = htons(sizeof(struct ip_hdr) + sizeof(struct icmp_hdr));
	ip->id = ip_pkt->id;
	ip->frag = ip_pkt->frag;
	ip->ttl = 64;
	ip->proto = 1;
	ip->source_addr = ip_pkt->dest_addr;
	ip->dest_addr = ip_pkt->source_addr;
	ip->checksum = 0;
	ip->checksum = htons(checksum((uint16_t *)ip, sizeof(struct ip_hdr)));

	/* create the ICMP header */
	struct icmp_hdr *icmp = (struct icmp_hdr *)((char *)eth + sizeof(struct ether_hdr) + sizeof(struct ip_hdr));
	icmp->mtype = type;
	icmp->mcode = code;
	if (type == 0) {
		struct icmp_hdr *orig_icmp_pkt = (struct icmp_hdr *)((char *)eth + sizeof(struct ether_hdr) + sizeof(struct ip_hdr));
		icmp->un_t.echo_t.id = orig_icmp_pkt->un_t.echo_t.id;
		icmp->un_t.echo_t.seq = orig_icmp_pkt->un_t.echo_t.seq;
	}
	icmp->check = 0;
	icmp->check = htons(checksum((uint16_t *)icmp, sizeof(struct icmp_hdr)));
}

int main(int argc, char *argv[])
{
	char buf[MAX_PACKET_LEN];

	// Do not modify this line
	init(argv + 2, argc - 2);

	/* best route table */
	struct route_table_entry *rte = malloc(MAX_RTABLE_ENTRIES * sizeof(struct route_table_entry));
	int rtable_size = read_rtable(argv[1], rte);
	DIE(rtable_size < 0, "read_rtable");

	/* create the trie */
	struct trie_node *root = NULL;
	for (int i = 0; i < rtable_size; i++) {
		trie_insert(&root, &rte[i]);
	}

	/* create the arp table */
	struct arp_table_entry *cache = NULL;
	int cache_size = 0;
	queue que = create_queue();

	while (1) {

		size_t interface;
		size_t len;

		interface = recv_from_any_link(buf, &len);
		DIE(interface < 0, "recv_from_any_links");

    // TODO: Implement the router forwarding logic

    /* Note that packets received are in network order,
		any header field which has more than 1 byte will need to be conerted to
		host order. For example, ntohs(eth_hdr->ether_type). The oposite is needed when
		sending a packet on the link, */

		/* current IP */
		char* curr_ip = get_interface_ip(interface);
		uint32_t curr_ip_int = inet_addr(curr_ip);

		/* curr pkt */
		struct ether_hdr *eth = (struct ether_hdr *)buf;
		uint8_t ethr_dest[6];
		memcpy(ethr_dest, eth->ethr_dhost, 6);
		uint16_t ethr_type = eth->ethr_type;

		/* get the current mac */
		uint8_t curr_mac[6];
		get_interface_mac(interface, curr_mac);

		/* drop the pkt which is not destined to us or everybody */
		if (memcmp(ethr_dest, curr_mac, 6) != 0 && memcmp(ethr_dest, "\xFF\xFF\xFF\xFF\xFF\xFF", 6) != 0) {
			continue;
		}

		if (ethr_type == htons(0x0800)) {
			/* the pkt is IP type */
			struct ip_hdr *ip = (struct ip_hdr *)(buf + sizeof(struct ether_hdr));

			/* the dest is the current router */
			if (curr_ip_int == ip->dest_addr) {
				/* Echo Request */

				/* create the echo reply */
				char echo_buf[sizeof(struct ether_hdr) + sizeof(struct ip_hdr) + sizeof(struct icmp_hdr)];
				memset(echo_buf, 0, sizeof(echo_buf));
				create_icmp(echo_buf, 0, 0, eth);

				/* send the echo reply */
				send_to_link(sizeof(struct ether_hdr) + sizeof(struct ip_hdr) + sizeof(struct icmp_hdr), echo_buf, interface);
				continue;
			}

			/* check the checksum */
			uint16_t old_checksum = ip->checksum;
			ip->checksum = 0;
			if (htons(checksum((uint16_t *)ip, sizeof(struct ip_hdr))) != old_checksum) {
				continue; // -> not a valid pkt
			}

			/* ttl */
			if (ip->ttl < 2) {
				/* send icmp */

				/* create the icmp pkt */
				char icmp_buf[sizeof(struct ether_hdr) + sizeof(struct ip_hdr) + sizeof(struct icmp_hdr)];
				memset(icmp_buf, 0, sizeof(icmp_buf));
				create_icmp(icmp_buf, 11, 0, eth);

				/* send the icmp pkt */
				send_to_link(sizeof(struct ether_hdr) + sizeof(struct ip_hdr) + sizeof(struct icmp_hdr), icmp_buf, interface);
				continue;
			}
			ip->ttl--;

			/* update the dest and checksum */
			ip->checksum = 0;
			ip->checksum = htons(checksum((uint16_t *)ip, sizeof(struct ip_hdr)));

			/* find the next hop */
			struct route_table_entry *best_route = trie_search(root, ntohl(ip->dest_addr));

			if (best_route == NULL) {
				/* send icmp */

				/* create the icmp pkt */
				char icmp_buf[sizeof(struct ether_hdr) + sizeof(struct ip_hdr) + sizeof(struct icmp_hdr)];
				memset(icmp_buf, 0, sizeof(icmp_buf));
				create_icmp(icmp_buf, 3, 0, eth);

				/* send the icmp pkt */
				send_to_link(sizeof(struct ether_hdr) + sizeof(struct ip_hdr) + sizeof(struct icmp_hdr), icmp_buf, interface);
				continue;
			}

			uint32_t next_hop = best_route->next_hop;
			size_t new_interface = best_route->interface;

			/* arp */
			uint8_t next_hop_mac[6];
			int found = 0;
			for (int i = 0; i < cache_size; i++) {
				if (cache[i].ip == next_hop) {
					memcpy(next_hop_mac, cache[i].mac, 6);
					found = 1;
					break;
				}
			}

			if (found) {
				get_interface_mac(new_interface, eth->ethr_shost);
				memcpy(eth->ethr_dhost, next_hop_mac, 6);

				/* send the packet */
				send_to_link(len, buf, new_interface);

			} else if (!found) {
				/* add the pkt into the que */
				char *buf_copy = malloc(len);
				memcpy(buf_copy, buf, len);
				queue_enq(que, buf_copy);

				/* create the arp request */
				char arp_buf[sizeof(struct ether_hdr) + sizeof(struct arp_hdr)];
				memset(arp_buf, 0, sizeof(arp_buf));

				struct ether_hdr *arp_eth = (struct ether_hdr *)arp_buf;
				arp_eth->ethr_type = htons(0x0806);
				get_interface_mac(new_interface, arp_eth->ethr_shost);
				memcpy(arp_eth->ethr_dhost, "\xFF\xFF\xFF\xFF\xFF\xFF", 6);

				struct arp_hdr *arp = (struct arp_hdr *)(arp_buf + sizeof(struct ether_hdr));
				arp->hw_type = htons(1);
				arp->proto_type = htons(0x0800);
				arp->hw_len = 6;
				arp->proto_len = 4;
				arp->opcode = htons(1);

				get_interface_mac(new_interface, arp->shwa);
				arp->sprotoa = inet_addr(get_interface_ip(new_interface));
				memset(arp->thwa, 0, 6);
				arp->tprotoa = next_hop;

				/* send the arp request */
				send_to_link(sizeof(struct ether_hdr) + sizeof(struct arp_hdr), arp_buf, new_interface);
			}

		} else if (ethr_type == htons(0x0806)) {
			/* get the ARP */

			struct arp_hdr *arp = (struct arp_hdr *)(buf + sizeof(struct ether_hdr));

			if (ntohs(arp->opcode) == 1) {
				/* arp request */

				/* check to see if i am the dest */
				if (curr_ip_int != arp->tprotoa) {
					continue;
				}

				/* create the arp reply */
				char arp_buf[sizeof(struct ether_hdr) + sizeof(struct arp_hdr)];
				memset(arp_buf, 0, sizeof(arp_buf));

				struct ether_hdr *arp_eth = (struct ether_hdr *)arp_buf;
				arp_eth->ethr_type = htons(0x0806);
				memcpy(arp_eth->ethr_dhost, arp->shwa, 6);
				memcpy(arp_eth->ethr_shost, curr_mac, 6);
				
				struct arp_hdr *arp_reply = (struct arp_hdr *)(arp_buf + sizeof(struct ether_hdr));
				arp_reply->hw_type = htons(1);
				arp_reply->proto_type = htons(0x0800);
				arp_reply->hw_len = 6;
				arp_reply->proto_len = 4;
				arp_reply->opcode = htons(2);

				arp_reply->tprotoa = arp->sprotoa;
				arp_reply->sprotoa = curr_ip_int;

				memcpy(arp_reply->shwa, curr_mac, 6);
				memcpy(arp_reply->thwa, arp->shwa, 6);

				/* send the arp reply */
				send_to_link(sizeof(struct ether_hdr) + sizeof(struct arp_hdr), arp_buf, interface);
				
			} else if (arp->opcode == ntohs(2)) {
				/* arp reply */

				/* add in the cache */
				struct arp_table_entry *new_entry = realloc(cache, sizeof(struct arp_table_entry) * (cache_size + 1));
				new_entry[cache_size].ip = arp->sprotoa;
				memcpy(new_entry[cache_size].mac, arp->shwa, 6);
				cache = new_entry;
				cache_size++;

				/* send the packets in the queue */
				queue temp = create_queue();
				int ctr = 0;
				while (!queue_empty(que)) {
					char *buf = queue_deq(que);
					struct ether_hdr *eth = (struct ether_hdr *)buf;
					struct ip_hdr *ip = (struct ip_hdr *)(buf + sizeof(struct ether_hdr));

					/* find the best route */
					struct route_table_entry *best_route = trie_search(root, ntohl(ip->dest_addr));

					if (best_route == NULL) {
						/* send icmp */
						
						/* create the icmp pkt */
						char icmp_buf[sizeof(struct ether_hdr) + sizeof(struct ip_hdr) + sizeof(struct icmp_hdr)];
						memset(icmp_buf, 0, sizeof(icmp_buf));
						create_icmp(icmp_buf, 3, 0, eth);
						
						/* send the icmp pkt */
						send_to_link(sizeof(struct ether_hdr) + sizeof(struct ip_hdr) + sizeof(struct icmp_hdr), icmp_buf, interface);
						continue;
					}

					uint32_t next_hop = best_route->next_hop;
					size_t new_interface = best_route->interface;

					uint8_t next_hop_mac[6];
					int found = 0;
					for (int i = 0; i < cache_size; i++) {
						if (cache[i].ip == next_hop) {
							memcpy(next_hop_mac, cache[i].mac, 6);
							found = 1;
							break;
						}
					}

					if (found) {
						get_interface_mac(interface, eth->ethr_shost);
						memcpy(eth->ethr_dhost, arp->shwa, 6);
						eth->ethr_type = htons(0x0800);

						send_to_link(sizeof(struct ether_hdr) + ntohs(ip->tot_len), buf, new_interface);
						free(buf);

					} else {
						queue_enq(temp, buf);
						ctr++;
					}
				}
				while (!queue_empty(temp)) {
					queue_enq(que, queue_deq(temp));
				}
				free(temp);
			}
		} else {
			/* the pkt is not IP or ARP type */
			continue;
		}
	}
}

