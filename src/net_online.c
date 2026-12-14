#include "net_online.h"

#include <juice/juice.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define NO_HDR          6u
#define NO_FLAG_RELIABLE 1u
#define NO_FLAG_ACK      2u
#define NO_RETRY_MS      200u
#define NO_DESC_RETRY_MS 2000u
#define NO_ANN_MS        2000u
#define NO_MAX_GUESTS    7u

static int no_dbg(void) {
    static int v = -1;
    if (v < 0) v = getenv("NO_DEBUG") ? 1 : 0;
    return v;
}
#define NO_DBG(...) do { if (no_dbg()) { fprintf(stderr, __VA_ARGS__); fflush(stderr); } } while (0)

uint64_t no_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000);
}

/* ---------------- base64 (SDP inside a single MQTT token) ---------------- */

static const char B64C[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int b64_enc(const uint8_t *in, int n, char *out, int cap) {
    int i, o = 0;
    for (i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < n) v |= (uint32_t)in[i + 1] << 8;
        if (i + 2 < n) v |= in[i + 2];
        if (o + 4 >= cap) return -1;
        out[o++] = B64C[(v >> 18) & 63u];
        out[o++] = B64C[(v >> 12) & 63u];
        out[o++] = (i + 1 < n) ? B64C[(v >> 6) & 63u] : '=';
        out[o++] = (i + 2 < n) ? B64C[v & 63u] : '=';
    }
    out[o] = '\0';
    return o;
}

static int b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static int b64_dec(const char *s, int n, uint8_t *out, int cap) {
    int i, o = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (i = 0; i < n; ++i) {
        int v;
        if (s[i] == '=') break;
        v = b64_val(s[i]);
        if (v < 0) return -1;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o >= cap) return -1;
            out[o++] = (uint8_t)((acc >> bits) & 0xFFu);
        }
    }
    return o;
}

/* ---------------- tiny signaling message parser ("k=v k=v") -------------- */

static int msg_field(const char *msg, char key, char *out, int cap) {
    const char *p = msg;
    while (*p) {
        const char *k;
        while (*p == ' ') ++p;
        k = p;
        while (*p && *p != ' ') ++p;
        if (p - k >= 2 && k[0] == key && k[1] == '=') {
            int n = (int)(p - k - 2);
            if (n >= cap) n = cap - 1;
            memcpy(out, k + 2, (size_t)n);
            out[n] = '\0';
            return 1;
        }
    }
    return 0;
}

/* ---------------- event ring (lock held) ---------------- */

static void ev_push(OnlineNet *n, uint8_t kind, uint8_t peer, uint8_t type,
                    const void *data, uint16_t len) {
    NoEvent *e;
    if (len > NO_MAX_PAYLOAD) len = NO_MAX_PAYLOAD;
    if (n->ev_count >= NO_MAX_EVENTS) {
        n->ev_head = (n->ev_head + 1u) % NO_MAX_EVENTS;
        n->ev_count--;
    }
    e = &n->events[n->ev_tail];
    e->kind = kind;
    e->peer = peer;
    e->type = type;
    e->pad = 0;
    e->len = len;
    if (len && data) memcpy(e->payload, data, len);
    n->ev_tail = (n->ev_tail + 1u) % NO_MAX_EVENTS;
    n->ev_count++;
}

/* ---------------- peer table (lock held) ---------------- */

static NoPeer *peer_by_id(OnlineNet *n, uint8_t id) {
    uint32_t i;
    for (i = 0; i < NO_MAX_PEERS; ++i)
        if (n->peers[i].used && n->peers[i].id == id) return &n->peers[i];
    return NULL;
}

static NoPeer *peer_by_gid(OnlineNet *n, uint32_t gid) {
    uint32_t i;
    for (i = 0; i < NO_MAX_PEERS; ++i)
        if (n->peers[i].used && n->peers[i].gid == gid) return &n->peers[i];
    return NULL;
}

static NoPeer *peer_alloc(OnlineNet *n, uint32_t gid, uint8_t id) {
    uint32_t i;
    for (i = 0; i < NO_MAX_PEERS; ++i) {
        NoPeer *p = &n->peers[i];
        if (!p->used) {
            memset(p, 0, sizeof *p);
            p->used = 1;
            p->id = id;
            p->gid = gid;
            p->owner = n;
            return p;
        }
    }
    return NULL;
}

static uint8_t peer_new_id(OnlineNet *n) {
    uint8_t id;
    for (id = 1; id <= NO_MAX_GUESTS; ++id) {
        uint32_t i;
        bool used = false;
        for (i = 0; i < NO_MAX_PEERS; ++i)
            if (n->peers[i].used && n->peers[i].id == id) { used = true; break; }
        if (!used) return id;
    }
    return 0;
}

/* ---------------- ICE callbacks (libjuice poll thread) ---------------- */

static void cb_state(juice_agent_t *agent, juice_state_t state, void *user_ptr);
static void cb_gather(juice_agent_t *agent, void *user_ptr);

static void cb_state(juice_agent_t *agent, juice_state_t state, void *user_ptr) {
    NoPeer *p = user_ptr;
    OnlineNet *n;
    (void)agent;
    if (!p) return;
    n = p->owner;
    if (!n) return;
    pthread_mutex_lock(&n->lock);
    NO_DBG("state peer=%u state=%d\n", (unsigned)p->id, (int)state);
    if (state == JUICE_STATE_CONNECTED || state == JUICE_STATE_COMPLETED) {
        if (!p->connected) {            p->connected = 1;
            p->last_rx_ms = no_now_ms();
            ev_push(n, NO_EV_JOINED, p->id, 0, NULL, 0);
        }
    } else if (state == JUICE_STATE_FAILED) {
        if (!p->failed) {
            p->failed = 1;
            ev_push(n, NO_EV_FAILED, p->id, 0, NULL, 0);
        }
    }
    pthread_mutex_unlock(&n->lock);
}

static void cb_gather(juice_agent_t *agent, void *user_ptr) {
    NoPeer *p = user_ptr;
    OnlineNet *n;
    (void)agent;
    if (!p || !p->owner) return;
    n = p->owner;
    pthread_mutex_lock(&n->lock);
    p->gather_done = 1;
    pthread_mutex_unlock(&n->lock);
    NO_DBG("gather done peer=%u\n", (unsigned)p->id);
}

static void cb_recv(juice_agent_t *agent, const char *data, size_t size, void *user_ptr) {
    NoPeer *p = user_ptr;
    OnlineNet *n;
    uint8_t type, flags;
    uint16_t seq, len;
    (void)agent;
    if (!p || !p->owner || size < NO_HDR) return;
    n = p->owner;
    type = (uint8_t)data[0];
    flags = (uint8_t)data[1];
    seq = (uint16_t)((uint8_t)data[2] | ((uint16_t)(uint8_t)data[3] << 8));
    len = (uint16_t)((uint8_t)data[4] | ((uint16_t)(uint8_t)data[5] << 8));
    if (len > NO_MAX_PAYLOAD || size < (size_t)(NO_HDR + len)) return;
    pthread_mutex_lock(&n->lock);
    if (!p->connected) {
        /* libjuice can deliver data before the CONNECTED state callback; the
         * first datagram is proof the pair is up, so promote it here too. */
        p->connected = 1;
        ev_push(n, NO_EV_JOINED, p->id, 0, NULL, 0);
    }
    p->last_rx_ms = no_now_ms();
    if (flags & NO_FLAG_ACK) {
        uint32_t s;
        for (s = 0; s < NO_REL_SLOTS; ++s)
            if (p->rel[s].used && p->rel[s].seq == seq) p->rel[s].used = 0;
        pthread_mutex_unlock(&n->lock);
        return;
    }
    if (flags & NO_FLAG_RELIABLE) {
        int diff = (int)(int16_t)(uint16_t)(seq - p->rx_last);
        int dup = 0;
        if (p->rx_seen == 0u) {
            p->rx_seen = 1;
            p->rx_last = seq;
        } else if (diff >= 64) {
            p->rx_seen = 1;
            p->rx_last = seq;
        } else if (diff > 0) {
            p->rx_seen = (p->rx_seen << diff) | 1u;
            p->rx_last = seq;
        } else if (diff > -64) {
            uint64_t bit = 1ull << (uint32_t)(-diff);
            dup = (p->rx_seen & bit) != 0u;
            p->rx_seen |= bit;
        } else {
            p->rx_seen = 1;
            p->rx_last = seq;
        }
        if (p->ack_count < NO_REL_SLOTS) p->acks[p->ack_count++] = seq;
        if (dup) {
            pthread_mutex_unlock(&n->lock);
            return;
        }
    }
    ev_push(n, NO_EV_PACKET, p->id, type, data + NO_HDR, len);
    pthread_mutex_unlock(&n->lock);
}

/* ---------------- framing (main thread) ---------------- */

static void send_raw(void *agent, uint8_t type, uint8_t flags, uint16_t seq,
                     const void *data, uint16_t len) {
    char buf[NO_HDR + NO_MAX_PAYLOAD];
    if (!agent) return;
    buf[0] = (char)type;
    buf[1] = (char)flags;
    buf[2] = (char)(seq & 0xFFu);
    buf[3] = (char)(seq >> 8);
    buf[4] = (char)(len & 0xFFu);
    buf[5] = (char)(len >> 8);
    if (len && data) memcpy(buf + NO_HDR, data, len);
    (void)juice_send((juice_agent_t *)agent, buf, (size_t)NO_HDR + len);
}

/* ---------------- agent setup (main thread) ---------------- */

static void *agent_start(NoPeer *p, const char *remote_sdp) {
    juice_config_t cfg;
    juice_agent_t *agent;
    memset(&cfg, 0, sizeof cfg);
    cfg.concurrency_mode = JUICE_CONCURRENCY_MODE_POLL;
    cfg.stun_server_host = NO_STUN_HOST;
    cfg.stun_server_port = (uint16_t)NO_STUN_PORT;
    cfg.cb_state_changed = cb_state;
    cfg.cb_gathering_done = cb_gather;
    cfg.cb_recv = cb_recv;
    cfg.user_ptr = p;
    agent = juice_create(&cfg);
    if (!agent) return NULL;
    /* Role is decided by call order: gather first = controlling (offerer),
     * remote description first = controlled (answerer). */
    if (remote_sdp) {
        if (juice_set_remote_description(agent, remote_sdp) != 0) {
            juice_destroy(agent);
            return NULL;
        }
        if (juice_gather_candidates(agent) != 0) {
            juice_destroy(agent);
            return NULL;
        }
    } else if (juice_gather_candidates(agent) != 0) {
        juice_destroy(agent);
        return NULL;
    }
    return agent;
}

/* ---------------- signaling ---------------- */

static bool publish_msg(OnlineNet *n, const char *topic, const char *msg) {
    return mqtt_publish(&n->mq, topic, msg, (uint16_t)strlen(msg));
}

static bool publish_sdp(OnlineNet *n, void *agent, uint32_t gid, bool answer) {
    int len, bl;
    if (!agent) return false;
    if (juice_get_local_description((juice_agent_t *)agent, n->sdp_buf, sizeof n->sdp_buf) < 0)
        return false;
    len = (int)strlen(n->sdp_buf);
    if (len <= 0) return false;
    bl = b64_enc((const uint8_t *)n->sdp_buf, len, n->b64_buf, (int)sizeof n->b64_buf);
    if (bl < 0) return false;
    snprintf(n->msg_buf, sizeof n->msg_buf, "g=%u d=%s", (unsigned)gid, n->b64_buf);
    return publish_msg(n, answer ? n->topic_j : n->topic_o, n->msg_buf);
}

static void scan_room(OnlineNet *n, const char *suffix) {
    char tmp[32];
    uint32_t code = (uint32_t)strtoul(suffix, NULL, 10);
    uint32_t i;
    uint8_t players = 0;
    uint64_t now = no_now_ms();
    if (code == 0u) return;
    if (msg_field(n->msg_buf, 'n', tmp, sizeof tmp)) players = (uint8_t)strtoul(tmp, NULL, 10);
    pthread_mutex_lock(&n->lock);
    for (i = 0; i < n->room_count; ++i) {
        if (n->rooms[i].code == code) {
            n->rooms[i].players = players;
            n->rooms[i].seen_ms = now;
            ev_push(n, NO_EV_ROOMS, 0, 0, NULL, 0);
            pthread_mutex_unlock(&n->lock);
            return;
        }
    }
    if (n->room_count < NO_MAX_ROOMS) {
        NoRoom *r = &n->rooms[n->room_count++];
        r->code = code;
        r->players = players;
        r->used = 1;
        r->seen_ms = now;
    }
    ev_push(n, NO_EV_ROOMS, 0, 0, NULL, 0);
    pthread_mutex_unlock(&n->lock);
}

static void host_on_answer(OnlineNet *n, uint32_t gid) {
    NoPeer *p;
    void *agent = NULL;
    uint8_t already = 0;
    int sl;
    if (!msg_field(n->msg_buf, 'd', n->b64_buf, (int)sizeof n->b64_buf)) return;
    sl = b64_dec(n->b64_buf, (int)strlen(n->b64_buf), (uint8_t *)n->sdp_buf, (int)sizeof n->sdp_buf - 1);
    if (sl <= 0) return;
    n->sdp_buf[sl] = '\0';
    pthread_mutex_lock(&n->lock);
    p = peer_by_gid(n, gid);
    if (p) {
        agent = p->agent;
        already = p->remote_set;
        if (!already) p->remote_set = 1;
    }
    pthread_mutex_unlock(&n->lock);
    if (agent && !already) (void)juice_set_remote_description((juice_agent_t *)agent, n->sdp_buf);
}

static void host_on_join(OnlineNet *n, uint32_t gid) {
    NoPeer *p;
    uint8_t id;
    void *agent;
    pthread_mutex_lock(&n->lock);
    if (peer_by_gid(n, gid)) {
        pthread_mutex_unlock(&n->lock);
        return;
    }
    id = peer_new_id(n);
    p = id ? peer_alloc(n, gid, id) : NULL;
    pthread_mutex_unlock(&n->lock);
    if (!p) return;
    agent = agent_start(p, NULL);
    NO_DBG("host join gid=%u id=%u agent=%p\n", (unsigned)gid, (unsigned)id, agent);
    pthread_mutex_lock(&n->lock);
    if (!agent) p->failed = 1;
    else p->agent = agent;
    pthread_mutex_unlock(&n->lock);
}

static void host_on_msg(OnlineNet *n) {
    char tmp[32];
    uint32_t gid;
    if (!msg_field(n->msg_buf, 'g', tmp, sizeof tmp)) return;
    gid = (uint32_t)strtoul(tmp, NULL, 10);
    if (gid == 0u) return;
    if (msg_field(n->msg_buf, 'd', tmp, sizeof tmp)) host_on_answer(n, gid);
    else host_on_join(n, gid);
}

static void guest_on_offer(OnlineNet *n) {
    char tmp[32];
    uint32_t gid;
    int sl;
    NoPeer *p;
    void *agent = NULL;
    uint8_t have = 0;
    if (!msg_field(n->msg_buf, 'g', tmp, sizeof tmp)) return;
    gid = (uint32_t)strtoul(tmp, NULL, 10);
    if (gid == 0u || gid != n->gid) return;
    if (!msg_field(n->msg_buf, 'd', n->b64_buf, (int)sizeof n->b64_buf)) return;
    sl = b64_dec(n->b64_buf, (int)strlen(n->b64_buf), (uint8_t *)n->sdp_buf, (int)sizeof n->sdp_buf - 1);
    if (sl <= 0) return;
    n->sdp_buf[sl] = '\0';
    pthread_mutex_lock(&n->lock);
    p = peer_by_gid(n, gid);
    if (p) {
        agent = p->agent;
        have = 1;
    } else {
        p = peer_alloc(n, gid, 0);
    }
    pthread_mutex_unlock(&n->lock);
    if (!p) return;
    if (have) {
        if (agent) (void)juice_set_remote_description((juice_agent_t *)agent, n->sdp_buf);
        return;
    }
    agent = agent_start(p, n->sdp_buf);
    pthread_mutex_lock(&n->lock);
    if (!agent) p->failed = 1;
    else { p->agent = agent; p->remote_set = 1; }
    pthread_mutex_unlock(&n->lock);
}

static void on_mqtt_msg(void *ud, const char *topic, const uint8_t *payload, uint16_t len) {
    OnlineNet *n = ud;
    NO_DBG("mqtt msg role=%u topic=%s len=%u\n", (unsigned)n->role, topic, (unsigned)len);
    if (len >= sizeof n->msg_buf) len = (uint16_t)(sizeof n->msg_buf - 1u);
    if (len) memcpy(n->msg_buf, payload, len);
    n->msg_buf[len] = '\0';
    if (n->role == NO_ROLE_SCAN) {
        if (strncmp(topic, "okie/lobby/", 11) == 0) scan_room(n, topic + 11);
    } else if (n->role == NO_ROLE_HOST) {
        if (strcmp(topic, n->topic_j) == 0) host_on_msg(n);
    } else if (n->role == NO_ROLE_GUEST) {
        if (strcmp(topic, n->topic_o) == 0) guest_on_offer(n);
    }
}

/* ---------------- public API ---------------- */

void no_init(OnlineNet *n) {
    memset(n, 0, sizeof *n);
    pthread_mutex_init(&n->lock, NULL);
    juice_set_log_level(JUICE_LOG_LEVEL_NONE);
    n->role = NO_ROLE_OFF;
}

static void topics(OnlineNet *n, uint32_t room) {
    snprintf(n->topic_j, sizeof n->topic_j, "okie/r/%lu/j", (unsigned long)room);
    snprintf(n->topic_o, sizeof n->topic_o, "okie/r/%lu/o", (unsigned long)room);
    snprintf(n->topic_lobby, sizeof n->topic_lobby, "okie/lobby/%lu", (unsigned long)room);
}

static bool mqtt_up(OnlineNet *n, const char *prefix, uint64_t now_ms) {
    char cid[32];
    unsigned r = (unsigned)(now_ms ^ ((uint64_t)getpid() << 12));
    snprintf(cid, sizeof cid, "%s%08x", prefix, r & 0xFFFFFFFFu);
    return mqtt_start(&n->mq, NO_MQTT_HOST, NO_MQTT_PORT, cid, on_mqtt_msg, n, now_ms);
}

bool no_host_start(OnlineNet *n, uint32_t room, uint64_t now_ms) {
    if (n->role != NO_ROLE_OFF) no_stop(n);
    memset(n->peers, 0, sizeof n->peers);
    memset(n->rooms, 0, sizeof n->rooms);
    n->peer_count = 0;
    n->room_count = 0;
    n->role = NO_ROLE_HOST;
    n->room = room;
    n->started_ms = now_ms;
    n->last_announce_ms = 0;
    topics(n, room);
    if (!mqtt_up(n, "okh", now_ms)) return false;
    mqtt_subscribe(&n->mq, n->topic_j);
    return true;
}

bool no_scan_start(OnlineNet *n, uint64_t now_ms) {
    if (n->role != NO_ROLE_OFF) no_stop(n);
    memset(n->rooms, 0, sizeof n->rooms);
    n->room_count = 0;
    n->role = NO_ROLE_SCAN;
    n->scanning = 1;
    n->started_ms = now_ms;
    if (!mqtt_up(n, "oks", now_ms)) return false;
    mqtt_subscribe(&n->mq, "okie/lobby/+");
    return true;
}

bool no_join(OnlineNet *n, uint32_t room, uint64_t now_ms) {
    char msg[32];
    if (n->role != NO_ROLE_OFF) no_stop(n);
    memset(n->peers, 0, sizeof n->peers);
    n->peer_count = 0;
    n->role = NO_ROLE_GUEST;
    n->room = room;
    n->gid = (uint32_t)(now_ms ^ ((uint64_t)getpid() << 8)) & 0xFFFFFFu;
    if (n->gid == 0u) n->gid = 1u;
    n->started_ms = now_ms;
    n->last_join_ms = 0;
    topics(n, room);
    if (!mqtt_up(n, "okg", now_ms)) return false;
    mqtt_subscribe(&n->mq, n->topic_o);
    snprintf(msg, sizeof msg, "g=%u", (unsigned)n->gid);
    publish_msg(n, n->topic_j, msg);
    n->last_join_ms = now_ms;
    return true;
}

void no_stop(OnlineNet *n) {
    void *agents[NO_MAX_PEERS];
    uint32_t i, k = 0;
    if (n->role == NO_ROLE_HOST && n->mq.connected)
        mqtt_publish_retain(&n->mq, n->topic_lobby, "", 0);
    n->role = NO_ROLE_OFF;
    n->scanning = 0;
    pthread_mutex_lock(&n->lock);
    for (i = 0; i < NO_MAX_PEERS; ++i) {
        if (n->peers[i].used && n->peers[i].agent) agents[k++] = n->peers[i].agent;
        memset(&n->peers[i], 0, sizeof n->peers[i]);
    }
    n->peer_count = 0;
    pthread_mutex_unlock(&n->lock);
    for (i = 0; i < k; ++i) juice_destroy((juice_agent_t *)agents[i]);
    mqtt_stop(&n->mq);
}

void no_pump(OnlineNet *n, uint64_t now_ms) {
    uint32_t i;
    if (n->role == NO_ROLE_OFF) return;
    {
        static uint64_t last_log;
        if (now_ms - last_log >= 1000u) {
            last_log = now_ms;
            NO_DBG("pump role=%u fd=%d tcp=%u conn=%u peers=%u rooms=%u\n",
                   (unsigned)n->role, n->mq.fd, (unsigned)n->mq.tcp_up,
                   (unsigned)n->mq.connected, (unsigned)no_peer_count(n),
                   (unsigned)no_room_count(n));
        }
    }
    mqtt_poll(&n->mq, now_ms);

    for (i = 0; i < NO_MAX_PEERS; ++i) {
        NoPeer *p = &n->peers[i];
        void *kill = NULL, *agent = NULL;
        uint32_t gid = 0;
        uint8_t do_desc = 0;
        uint16_t acks[NO_REL_SLOTS];
        NoRel rels[NO_REL_SLOTS];
        uint8_t na = 0, nr = 0, s;

        pthread_mutex_lock(&n->lock);
        if (p->used && p->failed) {
            kill = p->agent;
            ev_push(n, NO_EV_FAILED, p->id, 0, NULL, 0);
            memset(p, 0, sizeof *p);
        } else if (p->used && p->connected && now_ms - p->last_rx_ms > NO_PEER_TTL_MS) {
            kill = p->agent;
            ev_push(n, NO_EV_LEFT, p->id, 0, NULL, 0);
            memset(p, 0, sizeof *p);
        } else if (p->used) {
            agent = p->agent;
            gid = p->gid;
            if (p->gather_done && agent &&
                (!p->desc_sent || (!p->remote_set && now_ms - p->desc_ms > NO_DESC_RETRY_MS)))
                do_desc = 1;
            na = p->ack_count;
            if (na) memcpy(acks, p->acks, (size_t)na * sizeof(uint16_t));
            p->ack_count = 0;
            for (s = 0; s < NO_REL_SLOTS; ++s) {
                if (p->rel[s].used && p->rel[s].next_ms <= now_ms) {
                    rels[nr] = p->rel[s];
                    p->rel[s].next_ms = now_ms + NO_RETRY_MS;
                    nr++;
                }
            }
        }
        pthread_mutex_unlock(&n->lock);

        if (kill) juice_destroy((juice_agent_t *)kill);
        if (do_desc) {
            bool ok = publish_sdp(n, agent, gid, n->role == NO_ROLE_GUEST);
            NO_DBG("publish sdp gid=%u ok=%d sdp_len=%d\n", (unsigned)gid, (int)ok,
                   (int)strlen(n->sdp_buf));
            pthread_mutex_lock(&n->lock);
            if (ok && p->used) {
                p->desc_sent = 1;
                p->desc_ms = now_ms;
            }
            pthread_mutex_unlock(&n->lock);
        }
        for (s = 0; s < na; ++s) send_raw(agent, 0, NO_FLAG_ACK, acks[s], NULL, 0);
        for (s = 0; s < nr; ++s)
            send_raw(agent, rels[s].type, NO_FLAG_RELIABLE, rels[s].seq, rels[s].data, rels[s].len);
    }

    if (n->role == NO_ROLE_GUEST) {
        bool connected = false;
        pthread_mutex_lock(&n->lock);
        for (i = 0; i < NO_MAX_PEERS; ++i)
            if (n->peers[i].used && n->peers[i].connected) connected = true;
        pthread_mutex_unlock(&n->lock);
        if (!connected && !n->join_failed && now_ms - n->started_ms > NO_JOIN_TIMEOUT) {
            n->join_failed = 1;
            ev_push(n, NO_EV_FAILED, 0, 0, NULL, 0);
        } else if (!connected && now_ms - n->last_join_ms > NO_DESC_RETRY_MS) {
            char msg[32];
            snprintf(msg, sizeof msg, "g=%u", (unsigned)n->gid);
            publish_msg(n, n->topic_j, msg);
            n->last_join_ms = now_ms;
        }
    } else if (n->role == NO_ROLE_HOST) {
        if (now_ms - n->last_announce_ms > NO_ANN_MS) {
            uint32_t players = 1, c = 0;
            char msg[32];
            pthread_mutex_lock(&n->lock);
            for (i = 0; i < NO_MAX_PEERS; ++i)
                if (n->peers[i].used && n->peers[i].connected) c++;
            pthread_mutex_unlock(&n->lock);
            players += c;
            snprintf(msg, sizeof msg, "n=%u", (unsigned)players);
            mqtt_publish_retain(&n->mq, n->topic_lobby, msg, (uint16_t)strlen(msg));
            n->last_announce_ms = now_ms;
        }
    } else if (n->role == NO_ROLE_SCAN) {
        uint8_t changed = 0;
        uint32_t r;
        pthread_mutex_lock(&n->lock);
        for (r = 0; r < n->room_count; ) {
            if (now_ms - n->rooms[r].seen_ms > NO_ROOM_TTL_MS) {
                n->rooms[r] = n->rooms[n->room_count - 1u];
                n->room_count--;
                changed = 1;
            } else {
                r++;
            }
        }
        pthread_mutex_unlock(&n->lock);
        if (changed) ev_push(n, NO_EV_ROOMS, 0, 0, NULL, 0);
    }
}

bool no_pop(OnlineNet *n, NoEvent *out) {
    bool ok = false;
    pthread_mutex_lock(&n->lock);
    if (n->ev_count > 0u) {
        *out = n->events[n->ev_head];
        n->ev_head = (n->ev_head + 1u) % NO_MAX_EVENTS;
        n->ev_count--;
        ok = true;
    }
    pthread_mutex_unlock(&n->lock);
    return ok;
}

uint8_t no_role(OnlineNet *n) { return n->role; }

uint32_t no_room_count(OnlineNet *n) {
    uint32_t c;
    pthread_mutex_lock(&n->lock);
    c = n->room_count;
    pthread_mutex_unlock(&n->lock);
    return c;
}

NoRoom no_room_at(OnlineNet *n, uint32_t i) {
    NoRoom r;
    memset(&r, 0, sizeof r);
    pthread_mutex_lock(&n->lock);
    if (i < n->room_count) r = n->rooms[i];
    pthread_mutex_unlock(&n->lock);
    return r;
}

uint32_t no_peer_count(OnlineNet *n) {
    uint32_t i, c = 0;
    pthread_mutex_lock(&n->lock);
    for (i = 0; i < NO_MAX_PEERS; ++i)
        if (n->peers[i].used && n->peers[i].connected) c++;
    pthread_mutex_unlock(&n->lock);
    return c;
}

uint32_t no_peer_at(OnlineNet *n, uint32_t idx) {
    uint32_t i, c = 0, id = 0xFFu;
    pthread_mutex_lock(&n->lock);
    for (i = 0; i < NO_MAX_PEERS; ++i) {
        if (n->peers[i].used && n->peers[i].connected) {
            if (c == idx) { id = n->peers[i].id; break; }
            c++;
        }
    }
    pthread_mutex_unlock(&n->lock);
    return id;
}

int no_send(OnlineNet *n, uint8_t peer, uint8_t type,
            const void *data, uint16_t len, bool reliable) {
    NoPeer *p;
    void *agent;
    uint16_t seq = 0;
    if (len > NO_MAX_PAYLOAD) return 0;
    pthread_mutex_lock(&n->lock);
    p = peer_by_id(n, peer);
    if (!p || !p->connected || !p->agent) {
        pthread_mutex_unlock(&n->lock);
        return 0;
    }
    agent = p->agent;
    if (reliable) {
        uint8_t s, slot = NO_REL_SLOTS;
        for (s = 0; s < NO_REL_SLOTS; ++s)
            if (!p->rel[s].used) { slot = s; break; }
        if (slot == NO_REL_SLOTS) {
            pthread_mutex_unlock(&n->lock);
            return 0;
        }
        p->next_seq++;
        if (p->next_seq == 0u) p->next_seq++;
        seq = p->next_seq;
        p->rel[slot].used = 1;
        p->rel[slot].seq = seq;
        p->rel[slot].type = type;
        p->rel[slot].len = (uint8_t)len;
        p->rel[slot].next_ms = no_now_ms() + NO_RETRY_MS;
        if (len) memcpy(p->rel[slot].data, data, len);
    }
    pthread_mutex_unlock(&n->lock);
    send_raw(agent, type, reliable ? NO_FLAG_RELIABLE : 0u, seq, data, len);
    return 1;
}

int no_send_all(OnlineNet *n, uint8_t type, const void *data, uint16_t len, bool reliable) {
    uint8_t ids[NO_MAX_PEERS];
    uint32_t i, c = 0, sent = 0;
    pthread_mutex_lock(&n->lock);
    for (i = 0; i < NO_MAX_PEERS; ++i)
        if (n->peers[i].used && n->peers[i].connected) ids[c++] = n->peers[i].id;
    pthread_mutex_unlock(&n->lock);
    for (i = 0; i < c; ++i) sent += (uint32_t)no_send(n, ids[i], type, data, len, reliable);
    return (int)sent;
}
