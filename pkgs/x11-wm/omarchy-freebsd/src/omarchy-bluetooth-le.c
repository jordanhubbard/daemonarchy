/*
 * Bounded active BLE scan helper for omarchy-bluetooth.
 *
 * hccontrol(8)'s le_scan hardcodes duplicate filtering, which can hide scan
 * responses containing a device's local name.  This runs an active scan with
 * duplicate filtering off, prints each report as "<address>\t<local name>\n",
 * and always disables scanning before exiting.
 *
 * usage: omarchy-bluetooth-le [hci-node] [seconds]
 */

#include <sys/types.h>
#include <sys/endian.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>

static int
le_command(int s, uint16_t ocf, void *cp, size_t clen)
{
	unsigned char rp[16];
	struct bt_devreq r;

	memset(&r, 0, sizeof(r));
	memset(rp, 0, sizeof(rp));
	r.opcode = NG_HCI_OPCODE(NG_HCI_OGF_LE, ocf);
	r.cparam = cp;
	r.clen = clen;
	r.rparam = rp;
	r.rlen = sizeof(rp);

	if (bt_devreq(s, &r, 2) < 0 || r.rlen < 1 || rp[0] != 0x00)
		return (-1);
	return (0);
}

static void
print_report(const unsigned char *p, size_t len)
{
	bdaddr_t ba;
	char addr[18], name[64];
	const unsigned char *adv;
	uint8_t dlen;
	size_t i, off;

	if (len < 9)
		return;
	memcpy(ba.b, p + 2, sizeof(ba.b));
	dlen = p[8];
	adv = p + 9;
	if ((size_t)dlen > len - 9)
		dlen = len - 9;

	name[0] = '\0';
	for (off = 0; off + 1 < dlen; ) {
		uint8_t flen = adv[off];
		uint8_t type;
		size_t nlen;

		if (flen == 0 || off + 1 + flen > dlen)
			break;
		type = adv[off + 1];
		if ((type == 0x08 || type == 0x09) && flen > 1) {
			nlen = flen - 1;
			if (nlen >= sizeof(name))
				nlen = sizeof(name) - 1;
			memcpy(name, adv + off + 2, nlen);
			name[nlen] = '\0';
			break;
		}
		off += flen + 1;
	}
	for (i = 0; name[i] != '\0'; i++) {
		if ((unsigned char)name[i] < 0x20 || name[i] == 0x7f)
			name[i] = ' ';
	}
	while (i > 0 && name[i - 1] == ' ')
		name[--i] = '\0';

	bt_ntoa(&ba, addr);
	printf("%s\t%s\n", addr, name);
	fflush(stdout);
}

int
main(int argc, char **argv)
{
	static unsigned char buf[1024];
	ng_hci_le_set_scan_parameters_cp sp;
	ng_hci_le_set_scan_enable_cp se;
	struct bt_devfilter filter;
	time_t deadline;
	const char *node = "ubt0hci";
	int seconds = 8, s;

	if (argc > 1)
		node = argv[1];
	if (argc > 2)
		seconds = atoi(argv[2]);
	if (seconds < 1)
		seconds = 1;

	s = bt_devopen(node);
	if (s < 0) {
		perror("bt_devopen");
		return (1);
	}

	memset(&sp, 0, sizeof(sp));
	sp.le_scan_type = 1;		/* active scan (send SCAN_REQ) */
	sp.le_scan_interval = htole16(160);	/* 100 ms */
	sp.le_scan_window = htole16(80);	/* 50 ms */
	sp.own_address_type = 0;	/* public */
	sp.scanning_filter_policy = 0;	/* all */
	if (le_command(s, NG_HCI_OCF_LE_SET_SCAN_PARAMETERS, &sp, sizeof(sp)) < 0) {
		fprintf(stderr, "LE Set Scan Parameters failed\n");
		bt_devclose(s);
		return (1);
	}

	memset(&se, 0, sizeof(se));
	se.le_scan_enable = 1;
	se.filter_duplicates = 0;	/* keep scan responses too */
	if (le_command(s, NG_HCI_OCF_LE_SET_SCAN_ENABLE, &se, sizeof(se)) < 0) {
		fprintf(stderr, "LE Set Scan Enable failed\n");
		bt_devclose(s);
		return (1);
	}

	memset(&filter, 0, sizeof(filter));
	bt_devfilter_evt_set(&filter, NG_HCI_EVENT_LE);
	if (bt_devfilter(s, &filter, NULL) < 0)
		perror("bt_devfilter");

	deadline = time(NULL) + seconds;
	while (time(NULL) < deadline) {
		ng_hci_event_pkt_t *e = (ng_hci_event_pkt_t *)buf;
		ssize_t n;

		n = bt_devrecv(s, buf, sizeof(buf), 1);
		if (n < 0) {
			if (errno == ETIMEDOUT || errno == EAGAIN || errno == EINTR)
				continue;
			break;
		}
		if (n < (ssize_t)sizeof(*e) || e->type != NG_HCI_EVENT_PKT ||
		    e->event != NG_HCI_EVENT_LE)
			continue;
		if ((size_t)n < sizeof(*e) + sizeof(ng_hci_le_ep) +
		    sizeof(ng_hci_le_advertising_report_ep))
			continue;
		{
			ng_hci_le_ep *le = (ng_hci_le_ep *)(e + 1);
			ng_hci_le_advertising_report_ep *rep;
			unsigned char *p;
			size_t avail;
			int i;

			if (le->subevent_code != NG_HCI_LEEV_ADVREP)
				continue;
			rep = (ng_hci_le_advertising_report_ep *)(le + 1);
			p = (unsigned char *)(rep + 1);
			avail = (size_t)n - sizeof(*e) - sizeof(*le) -
			    sizeof(*rep);
			for (i = 0; i < rep->num_reports && avail >= 10; i++) {
				size_t rlen = 10 + p[8];

				if (rlen > avail)
					break;
				print_report(p, 9 + p[8]);
				p += rlen;
				avail -= rlen;
			}
		}
	}

	memset(&se, 0, sizeof(se));
	le_command(s, NG_HCI_OCF_LE_SET_SCAN_ENABLE, &se, sizeof(se));
	bt_devclose(s);
	return (0);
}
