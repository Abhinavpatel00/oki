#pragma once
#ifndef NET_MQTT_H
#define NET_MQTT_H

/*
 * net_mqtt.h -- minimal non-blocking MQTT 3.1.1 client (QoS 0) for signaling.
 *
 * No TLS, no threads, no allocation after start: PUBLISH/SUBSCRIBE ride a
 * plain TCP socket owned by the caller's frame loop (mqtt_poll).  Only the
 * handful of control packets a rendezvous needs are implemented: CONNECT,
 * CONNACK, SUBSCRIBE, SUBACK (ignored), PUBLISH (in/out), PINGREQ/PINGRESP.
 */

#include <stdbool.h>
#include <stdint.h>

#define MQTT_TOPIC_MAX 96
#define MQTT_MAX_SUBS  4
#define MQTT_BUF       8192

typedef void (*mqtt_msg_cb)(void *ud, const char *topic,
                            const uint8_t *payload, uint16_t len);

typedef struct Mqtt {
    int      fd;
    uint8_t  tcp_up;      /* TCP established, CONNECT sent */
    uint8_t  connected;   /* CONNACK received */
    uint8_t  pad[2];
    uint16_t port;
    char     host[64];
    char     client_id[32];
    char     subs[MQTT_MAX_SUBS][MQTT_TOPIC_MAX];
    uint32_t sub_count;
    uint16_t next_pid;
    uint64_t retry_ms;
    uint64_t ping_ms;
    uint64_t conn_ms;
    mqtt_msg_cb cb;
    void    *ud;
    uint8_t  rx[MQTT_BUF];
    uint32_t rx_len;
    uint8_t  tx[MQTT_BUF];
    uint32_t tx_len;
} Mqtt;

bool mqtt_start(Mqtt *m, const char *host, uint16_t port, const char *client_id,
                mqtt_msg_cb cb, void *ud, uint64_t now_ms);
void mqtt_stop(Mqtt *m);
bool mqtt_subscribe(Mqtt *m, const char *filter);
bool mqtt_publish(Mqtt *m, const char *topic, const void *data, uint16_t len);
/* Retained PUBLISH: broker keeps the last value and replays it on subscribe. */
bool mqtt_publish_retain(Mqtt *m, const char *topic, const void *data, uint16_t len);
void mqtt_poll(Mqtt *m, uint64_t now_ms);

#endif /* NET_MQTT_H */
