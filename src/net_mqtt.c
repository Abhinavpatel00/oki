#include "net_mqtt.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MQTT_KEEPALIVE_S 30u
#define MQTT_PING_MS     (20u * 1000u)
#define MQTT_RETRY_MS    2000u
#define MQTT_CONNACK_MS  10000u

static void mqtt__close(Mqtt *m) {
    if (m->fd >= 0) close(m->fd);
    m->fd = -1;
    m->tcp_up = 0;
    m->connected = 0;
    m->rx_len = 0;
    m->tx_len = 0;
}

static uint8_t *mqtt__varint(uint8_t *p, uint32_t v) {
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v) b |= 0x80u;
        *p++ = b;
    } while (v);
    return p;
}

static void mqtt__flush(Mqtt *m) {
    while (m->tx_len > 0u) {
        ssize_t w = send(m->fd, m->tx, m->tx_len, MSG_NOSIGNAL);
        if (w > 0) {
            uint32_t n = (uint32_t)w;
            memmove(m->tx, m->tx + n, m->tx_len - n);
            m->tx_len -= n;
            continue;
        }
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        mqtt__close(m);
        return;
    }
}

/* Append one MQTT control packet: fixed header byte, remaining length, body. */
static bool mqtt__packet(Mqtt *m, uint8_t hdr, const uint8_t *body, uint32_t len) {
    if (m->fd < 0) return false;
    if (m->tx_len + 5u + len > MQTT_BUF) return false;
    uint8_t *base = m->tx + m->tx_len;
    base[0] = hdr;
    uint8_t *e = mqtt__varint(base + 1, len);
    if (len) memcpy(e, body, len);
    m->tx_len = (uint32_t)(e - m->tx) + len;
    mqtt__flush(m);
    return m->fd >= 0;
}

static void mqtt__send_connect(Mqtt *m) {
    uint8_t body[80];
    uint8_t *q = body;
    uint16_t idl = (uint16_t)strlen(m->client_id);
    *q++ = 0; *q++ = 4; memcpy(q, "MQTT", 4); q += 4;
    *q++ = 4;                    /* protocol level */
    *q++ = 0x02;                 /* clean session */
    *q++ = 0; *q++ = (uint8_t)MQTT_KEEPALIVE_S;
    *q++ = (uint8_t)(idl >> 8); *q++ = (uint8_t)idl;
    memcpy(q, m->client_id, idl); q += idl;
    mqtt__packet(m, 0x10, body, (uint32_t)(q - body));
}

static void mqtt__send_sub(Mqtt *m, const char *filter) {
    uint8_t body[160];
    uint8_t *q = body;
    uint16_t tl = (uint16_t)strlen(filter);
    uint16_t pid = ++m->next_pid;
    *q++ = (uint8_t)(pid >> 8); *q++ = (uint8_t)pid;
    *q++ = (uint8_t)(tl >> 8);  *q++ = (uint8_t)tl;
    memcpy(q, filter, tl); q += tl;
    *q++ = 0; /* requested QoS 0 */
    mqtt__packet(m, 0x82, body, (uint32_t)(q - body));
}

bool mqtt_subscribe(Mqtt *m, const char *filter) {
    uint32_t i;
    if (!filter || !filter[0] || strlen(filter) >= MQTT_TOPIC_MAX) return false;
    for (i = 0; i < m->sub_count; ++i)
        if (strcmp(m->subs[i], filter) == 0) return true;
    if (m->sub_count < MQTT_MAX_SUBS) {
        strcpy(m->subs[m->sub_count], filter);
        m->sub_count++;
    }
    if (m->connected) mqtt__send_sub(m, filter);
    return true;
}

static bool mqtt__pub(Mqtt *m, const char *topic, const void *data, uint16_t len, bool retain) {
    uint8_t body[MQTT_BUF];
    uint8_t *q = body;
    uint16_t tl;
    if (!topic || !m->connected) return false;
    tl = (uint16_t)strlen(topic);
    if ((uint32_t)tl + 2u + len + 5u > MQTT_BUF) return false;
    *q++ = (uint8_t)(tl >> 8); *q++ = (uint8_t)tl;
    memcpy(q, topic, tl); q += tl;
    if (len) memcpy(q, data, len);
    return mqtt__packet(m, retain ? 0x31 : 0x30, body, 2u + tl + len);
}

bool mqtt_publish(Mqtt *m, const char *topic, const void *data, uint16_t len) {
    return mqtt__pub(m, topic, data, len, false);
}

bool mqtt_publish_retain(Mqtt *m, const char *topic, const void *data, uint16_t len) {
    return mqtt__pub(m, topic, data, len, true);
}

static void mqtt__handle(Mqtt *m, uint8_t hdr, const uint8_t *p, uint32_t rem, uint64_t now_ms) {
    uint8_t type = (uint8_t)(hdr >> 4);
    if (type == 2u) { /* CONNACK */
        if (rem >= 2u && p[1] == 0u) {
            uint32_t i;
            m->connected = 1;
            m->ping_ms = now_ms;
            for (i = 0; i < m->sub_count; ++i) mqtt__send_sub(m, m->subs[i]);
        } else {
            mqtt__close(m);
            m->retry_ms = now_ms + MQTT_RETRY_MS;
        }
    } else if (type == 3u) { /* PUBLISH */
        uint16_t tl;
        uint32_t off;
        uint8_t qos = (uint8_t)((hdr >> 1) & 3u);
        if (rem < 2u) return;
        tl = (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
        off = 2u + tl + (qos ? 2u : 0u);
        if (2u + tl > rem || off > rem) return;
        if (tl < MQTT_TOPIC_MAX && m->cb) {
            char topic[MQTT_TOPIC_MAX];
            memcpy(topic, p + 2, tl);
            topic[tl] = '\0';
            m->cb(m->ud, topic, p + off, (uint16_t)(rem - off));
        }
    }
}

static bool mqtt__parse(Mqtt *m, uint64_t now_ms) {
    while (m->rx_len >= 2u) {
        uint32_t rem = 0, mul = 1, i = 1;
        while (i < m->rx_len) {
            uint8_t b = m->rx[i++];
            rem += (uint32_t)(b & 0x7Fu) * mul;
            mul *= 128u;
            if (!(b & 0x80u)) break;
            if (mul > (1u << 21)) return false;
        }
        if (m->rx[i - 1] & 0x80u) return true; /* remaining length incomplete */
        if (rem > MQTT_BUF || i + rem > m->rx_len) return true;
        mqtt__handle(m, m->rx[0], m->rx + i, rem, now_ms);
        if (m->fd < 0) return false;
        memmove(m->rx, m->rx + i + rem, m->rx_len - (i + rem));
        m->rx_len -= i + rem;
    }
    return true;
}

static void mqtt__try_connect(Mqtt *m, uint64_t now_ms) {
    struct pollfd pfd;
    if (m->fd >= 0 && !m->tcp_up) {
        int err = 0;
        socklen_t el = sizeof(err);
        pfd.fd = m->fd; pfd.events = POLLOUT; pfd.revents = 0;
        if (poll(&pfd, 1, 0) <= 0) return;
        if (getsockopt(m->fd, SOL_SOCKET, SO_ERROR, &err, &el) != 0 || err != 0) {
            mqtt__close(m);
            m->retry_ms = now_ms + MQTT_RETRY_MS;
            return;
        }
        m->tcp_up = 1;
        m->conn_ms = now_ms;
        mqtt__send_connect(m);
        return;
    }
    if (m->fd >= 0) return;
    if (now_ms < m->retry_ms) return;
    {
        struct addrinfo hints, *res = NULL;
        char port[8];
        int fd;
        memset(&hints, 0, sizeof hints);
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        snprintf(port, sizeof port, "%u", (unsigned)m->port);
        if (getaddrinfo(m->host, port, &hints, &res) != 0 || !res) {
            m->retry_ms = now_ms + 3000u;
            return;
        }
        fd = socket(res->ai_family, res->ai_socktype, 0);
        if (fd >= 0) {
            int fl = fcntl(fd, F_GETFL, 0);
            (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
            if (connect(fd, res->ai_addr, res->ai_addrlen) != 0 && errno != EINPROGRESS) {
                close(fd);
                fd = -1;
            }
        }
        freeaddrinfo(res);
        if (fd < 0) {
            m->retry_ms = now_ms + 3000u;
            return;
        }
        m->fd = fd;
        m->tcp_up = 0;
    }
}

void mqtt_poll(Mqtt *m, uint64_t now_ms) {
    ssize_t n;
    if (m->fd < 0) {
        mqtt__try_connect(m, now_ms);
        return;
    }
    if (!m->tcp_up) {
        mqtt__try_connect(m, now_ms);
        return;
    }
    if (!m->connected) {
        if (now_ms - m->conn_ms > MQTT_CONNACK_MS) {
            mqtt__close(m);
            m->retry_ms = now_ms + MQTT_RETRY_MS;
            return;
        }
    }
    while (m->rx_len < MQTT_BUF) {
        n = recv(m->fd, m->rx + m->rx_len, MQTT_BUF - m->rx_len, 0);
        if (n > 0) {
            m->rx_len += (uint32_t)n;
            if (n < (ssize_t)(MQTT_BUF - m->rx_len)) continue;
            break;
        }
        if (n == 0) {
            mqtt__close(m);
            m->retry_ms = now_ms + MQTT_RETRY_MS;
            return;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        mqtt__close(m);
        m->retry_ms = now_ms + MQTT_RETRY_MS;
        return;
    }
    if (!mqtt__parse(m, now_ms)) {
        mqtt__close(m);
        m->retry_ms = now_ms + MQTT_RETRY_MS;
        return;
    }
    if (m->connected && now_ms - m->ping_ms >= MQTT_PING_MS) {
        m->ping_ms = now_ms;
        mqtt__packet(m, 0xC0u, NULL, 0u);
    }
}

bool mqtt_start(Mqtt *m, const char *host, uint16_t port, const char *client_id,
                mqtt_msg_cb cb, void *ud, uint64_t now_ms) {
    memset(m, 0, sizeof *m);
    m->fd = -1;
    m->port = port;
    m->cb = cb;
    m->ud = ud;
    m->retry_ms = now_ms;
    snprintf(m->host, sizeof m->host, "%s", host);
    snprintf(m->client_id, sizeof m->client_id, "%s", client_id);
    return true;
}

void mqtt_stop(Mqtt *m) {
    mqtt__close(m);
}
