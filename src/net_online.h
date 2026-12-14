#pragma once
#ifndef NET_ONLINE_H
#define NET_ONLINE_H

/*
 * net_online.h -- internet play for Bounce Up: libjuice ICE + MQTT rendezvous.
 *
 * Topology stays the host-star the LAN mode already uses: the host runs one
 * ICE agent per guest, guests run one agent to the host, snapshots are
 * unreliable datagrams, control packets are retransmitted until acked.
 * Candidates are exchanged through a public MQTT broker (no server to run);
 * direct P2P only -- there is no TURN relay, so symmetric/CGNAT pairs fail.
 */

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#include "net_mqtt.h"

#define NO_ROLE_OFF   0u
#define NO_ROLE_HOST  1u
#define NO_ROLE_SCAN  2u
#define NO_ROLE_GUEST 3u

#define NO_MAX_PEERS     8u
#define NO_MAX_ROOMS     8u
#define NO_MAX_PAYLOAD   224u
#define NO_MAX_EVENTS    64u

#define NO_REL_SLOTS     8u
#define NO_REL_BYTES     64u

#define NO_STUN_HOST  "stun.l.google.com"
#define NO_STUN_PORT  19302u
#define NO_MQTT_HOST  "broker.hivemq.com"
#define NO_MQTT_PORT  1883u

#define NO_ROOM_TTL_MS   9000u
#define NO_PEER_TTL_MS   12000u
#define NO_JOIN_TIMEOUT  20000u

#define NO_EV_JOINED   1u
#define NO_EV_LEFT     2u
#define NO_EV_PACKET   3u
#define NO_EV_FAILED   4u
#define NO_EV_ROOMS    5u

typedef struct NoRel {
    uint16_t seq;
    uint8_t  used;
    uint8_t  type;
    uint8_t  len;
    uint8_t  pad;
    uint64_t next_ms;
    uint8_t  data[NO_REL_BYTES];
} NoRel;

typedef struct NoPeer {
    uint8_t  used;
    uint8_t  id;
    uint8_t  connected;
    uint8_t  failed;
    uint8_t  gather_done;
    uint8_t  desc_sent;
    uint8_t  remote_set;
    uint8_t  pad;
    uint32_t gid;
    void    *agent;             /* juice_agent_t * */
    uint16_t next_seq;
    uint16_t rx_last;
    uint64_t rx_seen;
    uint64_t last_rx_ms;
    uint64_t desc_ms;
    uint16_t acks[NO_REL_SLOTS];
    uint8_t  ack_count;
    NoRel    rel[NO_REL_SLOTS];
    struct OnlineNet *owner;
} NoPeer;

typedef struct NoEvent {
    uint8_t  kind;
    uint8_t  peer;
    uint8_t  type;
    uint8_t  pad;
    uint16_t len;
    uint8_t  payload[NO_MAX_PAYLOAD];
} NoEvent;

typedef struct NoRoom {
    uint32_t code;
    uint8_t  players;
    uint8_t  used;
    uint16_t pad;
    uint64_t seen_ms;
} NoRoom;

typedef struct OnlineNet {
    uint8_t  role;
    uint8_t  scanning;
    uint8_t  join_failed;
    uint8_t  pad;
    uint32_t room;
    uint32_t gid;
    uint32_t next_peer_id;
    uint64_t started_ms;
    uint64_t last_announce_ms;
    uint64_t last_join_ms;
    NoPeer   peers[NO_MAX_PEERS];
    uint32_t peer_count;
    NoRoom   rooms[NO_MAX_ROOMS];
    uint32_t room_count;
    NoEvent  events[NO_MAX_EVENTS];
    uint32_t ev_head;
    uint32_t ev_tail;
    uint32_t ev_count;
    Mqtt     mq;
    char     topic_j[48];
    char     topic_o[48];
    char     topic_lobby[48];
    char     sdp_buf[4096];
    char     b64_buf[5600];
    char     msg_buf[5900];
    pthread_mutex_t lock;
} OnlineNet;

uint64_t no_now_ms(void);

void no_init(OnlineNet *n);
bool no_host_start(OnlineNet *n, uint32_t room, uint64_t now_ms);
bool no_scan_start(OnlineNet *n, uint64_t now_ms);
bool no_join(OnlineNet *n, uint32_t room, uint64_t now_ms);
void no_stop(OnlineNet *n);

void no_pump(OnlineNet *n, uint64_t now_ms);
bool no_pop(OnlineNet *n, NoEvent *out);

uint8_t  no_role(OnlineNet *n);
uint32_t no_room_count(OnlineNet *n);
NoRoom   no_room_at(OnlineNet *n, uint32_t i);
uint32_t no_peer_count(OnlineNet *n);
uint32_t no_peer_at(OnlineNet *n, uint32_t i);

int no_send(OnlineNet *n, uint8_t peer, uint8_t type,
            const void *data, uint16_t len, bool reliable);
int no_send_all(OnlineNet *n, uint8_t type,
                const void *data, uint16_t len, bool reliable);

#endif /* NET_ONLINE_H */
