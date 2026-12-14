/* Host-side smoke test for net_online: two processes, one room code.
 * host:  oknet host 1234567
 * guest: oknet guest 1234567
 * Exits 0 when a reliable packet made the round trip. */
#include "net_online.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    OnlineNet n;
    uint64_t t0, deadline;
    uint32_t room;
    int host, done = 0, connected = 0;
    if (argc < 3) {
        fprintf(stderr, "usage: %s host|guest <room>\n", argv[0]);
        return 2;
    }
    host = strcmp(argv[1], "host") == 0;
    room = (uint32_t)strtoul(argv[2], NULL, 10);
    no_init(&n);
    t0 = no_now_ms();
    deadline = t0 + 40000u;
    if (host) {
        if (!no_host_start(&n, room, t0)) return 2;
    } else if (strcmp(argv[1], "scan") == 0) {
        if (!no_scan_start(&n, t0)) return 2;
    } else {
        if (!no_join(&n, room, t0)) return 2;
    }
    while (no_now_ms() < deadline) {
        NoEvent ev;
        no_pump(&n, no_now_ms());
        while (no_pop(&n, &ev)) {
            if (ev.kind == NO_EV_JOINED) {
                connected = 1;
                printf("%s: ICE connected peer=%u\n", argv[1], ev.peer);
                fflush(stdout);
                no_send_all(&n, 200, "ping", 4, true);
            } else if (ev.kind == NO_EV_PACKET) {
                char msg[256];
                uint16_t l = ev.len < sizeof msg - 1u ? ev.len : (uint16_t)(sizeof msg - 1u);
                memcpy(msg, ev.payload, l);
                msg[l] = '\0';
                printf("%s: packet type=%u peer=%u len=%u '%s'\n",
                       argv[1], ev.type, ev.peer, ev.len, msg);
                fflush(stdout);
                if (ev.type == 201) done = 1;
                if (ev.type == 200) no_send_all(&n, 201, "pong", 4, true);
            } else if (ev.kind == NO_EV_FAILED) {
                printf("%s: failed\n", argv[1]);
                fflush(stdout);
            } else if (ev.kind == NO_EV_ROOMS) {
                printf("%s: rooms=%u", argv[1], no_room_count(&n));
                for (uint32_t i = 0; i < no_room_count(&n); ++i) {
                    NoRoom r = no_room_at(&n, i);
                    printf(" [%05u %uP]", (unsigned)r.code, (unsigned)r.players);
                }
                printf("\n");
                fflush(stdout);
            }
        }
        if (done) break;
        usleep(20000);
    }
    printf("%s: connected=%d done=%d peers=%u\n", argv[1], connected, done,
           no_peer_count(&n));
    no_stop(&n);
    return done ? 0 : 1;
}
