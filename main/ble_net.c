// BLE NET (see ble_net.h; the wire format: ble_net_wire.h). All logs have the tag "blenet".
//
// THE SERVICE. ble_core.c puts it into the GATT table at each start of the stack, after the GAP and GATT services
// (its handles do not move when the services of the apps change): rx (write without response, the phone to the
// board) and tx (notify, the board to the phone), both only on an encrypted link. A central may use it only when it
// is the bonded iPhone of ios_link.c on an encrypted, bonded link (CONFIG_TFN_BLE_NET_TEST_ANY_BOND, a test build
// only: any bonded central); the board ignores the subscriptions and the writes of the others.
//
// THE STREAM. The phone subscribes to tx, then it sends HELLO. Each HELLO of the phone starts the stream of the board
// (HELLO, then STATE) and puts the network interface up; BYE (each way), the end of the subscription or of the link put
// it down. The subscription itself sends nothing: iOS confirms it to the app of the phone after the write of the CCCD,
// and the app can lose a notification that comes before that.
//
// THE NETWORK INTERFACE: a netif of lwIP with no link layer (the IP packets go into the frames as they are):
// 10.77.0.2/30, the gateway 10.77.0.1, MTU 1280. It is the default route (and 10.77.0.1 the DNS server) only while
// the WiFi station has no IP address: the events of the WiFi switch it. esp_netif also chooses a default interface at
// its own events (a WiFi connection, the hotspot); the link wraps netif_set_default (main/CMakeLists.txt): while BLE
// NET is the default, a choice of esp_netif is kept for later and given back when the WiFi has an IP again.
//
// THE FLOW. The frames of the board wait in a queue of whole frames in PSRAM (ble_net_wire.h); a full queue drops new
// IP frames, never a part of a frame and never HELLO, STATE or BYE. The notifications take their buffers from a pool of
// their own (PSRAM), not from the buffers of NimBLE that the iPhone link and the services of the apps use. When the
// pool is empty, the notifications wait: NimBLE gives each buffer back once the controller took its packet, and the
// put callback of the pool sends the next ones. That callback is the event of a sent packet: nothing is polled.
//
// THE SPEED. The first IP frame (each way) asks for the 2M PHY and the short connection interval (15 ms: ios_link.c
// owns the connection parameters of the iPhone and asks for it while ble_net_busy()); a one-shot timer, armed again by
// each IP frame, gives the link back to the long interval of ios_link.c after IDLE_MS with no IP frame. While the
// companion app is on the screen of the phone (ACTIVE), the short interval stays: the next tap has no wait.
#include "sdkconfig.h"
#if CONFIG_TFN_BLE_NET
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_wifi.h"
#include "esp_http_client.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_uuid.h"
#include "services/gatt/ble_svc_gatt.h"
#include "os/os_mbuf.h"
#include "os/os_mempool.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/ip4_addr.h"
#include "lwip/dns.h"
#include "lwip/tcpip.h"
#include "app.h"
#include "settings.h"
#include "ble_core.h"
#include "ios_link.h"
#include "web_server.h"
#include "ble_net.h"
#include "ble_net_wire.h"
#include "net.h"

static const char *TAG = "blenet";

#define SVC_UUID   "e8b80001-4f68-4ef0-85dd-4ab07ad0037c"
#define RX_UUID    "e8b80002-4f68-4ef0-85dd-4ab07ad0037c"
#define TX_UUID    "e8b80003-4f68-4ef0-85dd-4ab07ad0037c"
#define CONN_NONE  BLE_HS_CONN_HANDLE_NONE
#define IDLE_MS    5000      // no IP frame for this long: the long connection interval again
#define QUEUE      16384     // the queue of the stream of the board (PSRAM)
#define NOTE_MAX   244       // the longest notification: an ATT MTU of 247, one packet of 251 bytes (no fragments)
#define POOL_N     12        // the buffers of the notifications that NimBLE can hold at a time
#define POOL_BLK   304       // one buffer: the mbuf header, LEAD and NOTE_MAX bytes
#define LEAD       24        // the room in front of the data for the ATT, L2CAP and HCI headers
#define KEY_TABLE  "bn_tbl"  // the store: the table with BLE NET was announced (Service Changed)
#define ADDR(a, b) PP_HTONL(LWIP_MAKEU32(10, 77, a, b))
#if CONFIG_TFN_BLE_NET_TEST_ANY_BOND
#define TEST_NOTE "; A TEST BUILD: any bonded central may use it"
#else
#define TEST_NOTE ""
#endif

// ---------------------------------------------------------------- the state
static ble_uuid_any_t s_uuid[3];
static uint16_t s_val_rx, s_val_tx;
static struct ble_gatt_chr_def s_chr[3];
static struct ble_gatt_svc_def s_svc[2];
static struct ble_gap_event_listener s_listener;
static bool s_listening;

// the session (the host task, unless noted)
static volatile uint16_t s_conn = CONN_NONE;  // the central of the session
static volatile bool s_sub;                   // it subscribed to tx (or NimBLE restored its subscription)
static volatile bool s_run;                   // the stream of the board runs (HELLO went; no BYE yet)
static volatile bool s_up;                    // the HELLO of the phone came: the network interface is up
static volatile bool s_busy;                  // the short connection interval (IP frames flow)
static bool s_tuned;                          // tune() ran for s_conn
static bool s_phy_wait;                       // the request of the 2M PHY runs
static uint32_t s_ip_out;                     // the tcpip task queued an IP frame (the pump asks for the speed)
static volatile bool s_state_due;             // STATE changed (WiFi, the open app): the pump sends it
static uint32_t s_blocked;                    // the pump waits for a buffer of the pool
static uint32_t s_kicked;  // the pump is on the queue of the host task (32 bits: native atomics, no libatomic)
static bool s_active;      // the companion app is on the screen of the phone
static bool s_sent_wifi;   // the last STATE that went
static char s_sent_app[32];
static uint32_t s_n_rx_ip, s_n_tx_ip, s_n_rx_drop, s_n_tx_drop, s_n_notes;

static bnw_rx_t s_rx EXT_RAM_BSS_ATTR;
static uint8_t s_qbuf[QUEUE] EXT_RAM_BSS_ATTR;
static bnw_ring_t s_q;  // (under s_qlock: the tcpip task puts IP frames, the host task the rest and the pump)
static SemaphoreHandle_t s_qlock;
static StaticSemaphore_t s_qlock_buf;

static struct os_mempool_ext s_mpe;
static struct os_mbuf_pool s_omp;
static os_membuf_t s_pool_mem[OS_MEMPOOL_SIZE(POOL_N, POOL_BLK)] EXT_RAM_BSS_ATTR;
static bool s_pool_ok;

// the network (the tcpip task, unless noted)
static struct netif s_nif;
static bool s_nif_made, s_nif_up;
static volatile bool s_routed;   // BLE NET is the default route, 10.77.0.1 the DNS server
static struct netif *s_def_was;  // the default interface that esp_netif chose (given back after BLE NET)
static ip_addr_t s_dns_was;
static volatile bool s_wifi_ip;  // the WiFi station has an IP address (the event task)
static bool s_events;

static void pump(void);
static void idle_end(void);
// (armed at 0: the pump on the host task, from the other tasks. Their functions are set in ble_net_gatt: the timers
// stay in the .bss in PSRAM)
static ble_timer_t s_pump_t, s_idle_t;

static void kick(void)
{
    if (!__atomic_exchange_n(&s_kicked, 1, __ATOMIC_ACQ_REL)) {
        ble_timer_arm(&s_pump_t, 0);
    }
}

// ---------------------------------------------------------------- the speed (the host task)
// 251-byte packets and the 2M PHY, one time for each link. The iPhone mostly sets the 2M PHY itself after it connects:
// a request for what the link has already would only collide with the one for the interval (0x22a)
static void tune(void)
{
    uint8_t tx = 0, rx = 0;
    if (s_tuned) {
        return;
    }
    s_tuned = true;
    const int r1 = ble_gap_set_data_len(s_conn, 251, 2120);
    const int r2 = ble_gap_read_le_phy(s_conn, &tx, &rx);
    if (!r2 && tx == BLE_GAP_LE_PHY_2M && rx == BLE_GAP_LE_PHY_2M) {
        ESP_LOGI(TAG, "asking for 251-byte packets (%d); the link is on the 2M PHY", r1);
        return;
    }
    const int r3 = ble_gap_set_prefered_le_phy(s_conn, BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK, 0);
    s_phy_wait = !r3;
    ESP_LOGI(TAG, "asking for 251-byte packets (%d) and the 2M PHY (%d)", r1, r3);
}

// the interval for s_busy
static void interval(void)
{
    if (s_phy_wait) {
        return;  // (one request at a time: BLE_GAP_EVENT_PHY_UPDATE_COMPLETE goes on)
    }
    if (!ios_link_speed_update(s_conn) && s_busy) {
        // (a central that is not the iPhone link, a test build: the board asks for 15 ms itself)
        const struct ble_gap_upd_params p = {.itvl_min = 12, .itvl_max = 12, .latency = 0, .supervision_timeout = 600};
        ESP_LOGI(TAG, "asking for 15 ms: %d", ble_gap_update_params(s_conn, &p));
    }
}

static void speed(bool busy)
{
    if (busy == s_busy) {
        return;
    }
    s_busy = busy;
    if (s_conn == CONN_NONE) {
        return;
    }
    if (busy) {
        tune();
    }
    interval();
    ESP_LOGI(TAG, "%s", busy ? "IP frames flow: the short connection interval" : "no IP frame: the long interval");
}

static void ip_frame(void)
{
    speed(true);
    if (!s_active) {
        ble_timer_arm(&s_idle_t, IDLE_MS);
    }
}

// ACTIVE of the phone, or its end (BYE, a new stream, the end of the session)
static void active_set(bool on)
{
    if (on == s_active) {
        return;
    }
    s_active = on;
    ESP_LOGI(TAG, "the companion app is %s", on ? "on the screen: the short interval stays" : "not on the screen");
    if (on) {
        ble_timer_stop(&s_idle_t);
        speed(true);
    } else {
        ble_timer_arm(&s_idle_t, IDLE_MS);
    }
}

static void idle_end(void)
{
    speed(false);
}

// ---------------------------------------------------------------- the network interface (the tcpip task)
void __real_netif_set_default(struct netif *n);
// (the wrap: esp_netif and the other parts of the OS set the default interface through this)
void __wrap_netif_set_default(struct netif *n)
{
    s_def_was = n;
    if (!s_routed) {
        __real_netif_set_default(n);
    }
}

static bool nif_exists(const struct netif *n)
{
    struct netif *x;
    NETIF_FOREACH(x)
    {
        if (x == n) {
            return true;
        }
    }
    return false;
}

// the rule: the default route and the DNS server go over BLE NET while the link is up and the WiFi has no IP
static esp_err_t route_apply(void *ctx)
{
    (void)ctx;
    const bool want = s_nif_up && !s_wifi_ip;
    const ip_addr_t gw = IPADDR4_INIT(ADDR(0, 1));
    if (want && !s_routed) {
        s_def_was = netif_default;
        s_dns_was = *dns_getserver(0);
        s_routed = true;
        __real_netif_set_default(&s_nif);
        dns_setserver(0, &gw);
        ESP_LOGI(TAG, "the default route and the DNS server go over BLE NET (the WiFi has no IP)");
    } else if (!want && s_routed) {
        s_routed = false;
        struct netif *n = s_def_was != &s_nif && nif_exists(s_def_was) ? s_def_was : NULL;
        if (!n) {
            // (no choice of esp_netif kept, or the VPN gave back BLE NET as its old default: the WiFi station)
            esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
            n = sta ? esp_netif_get_netif_impl(sta) : NULL;
        }
        __real_netif_set_default(n);
        if (ip_addr_cmp(dns_getserver(0), &gw)) {
            dns_setserver(0, &s_dns_was);
        }
        ESP_LOGI(TAG, "the default route goes back to %c%c", n ? n->name[0] : '-', n ? n->name[1] : '-');
    }
    net_changed();
    return ESP_OK;
}

static err_t nif_output(struct netif *n, struct pbuf *p, const ip4_addr_t *to)
{
    (void)n;
    (void)to;
    bool ok = false;
    if (s_up && p->tot_len <= BNW_MAX_IP) {
        xSemaphoreTake(s_qlock, portMAX_DELAY);
        ok = s_run && bnw_ring_begin(&s_q, BNW_IP, p->tot_len);
        for (const struct pbuf *q = p; ok && q; q = q->next) {
            bnw_ring_put(&s_q, q->payload, q->len);
        }
        xSemaphoreGive(s_qlock);
    }
    if (!ok) {
        s_n_tx_drop++;
        return ERR_OK;  // (a dropped packet: TCP sends it again)
    }
    s_n_tx_ip++;
    __atomic_store_n(&s_ip_out, 1, __ATOMIC_RELEASE);
    kick();
    return ERR_OK;
}

static err_t nif_linkoutput(struct netif *n, struct pbuf *p)
{
    (void)n;
    (void)p;
    return ERR_IF;  // (no link layer)
}

static err_t nif_init(struct netif *n)
{
    n->name[0] = 'b';
    n->name[1] = 'n';
    n->mtu = BNW_MAX_IP;
    n->output = nif_output;
    n->linkoutput = nif_linkoutput;
    n->flags = 0;  // (point to point: no ARP, no broadcast)
    return ERR_OK;
}

static esp_err_t nif_set(void *ctx)
{
    const bool up = ctx != NULL;
    if (up && !s_nif_made) {
        ip4_addr_t ip, mask, gw;
        ip4_addr_set_u32(&ip, ADDR(0, 2));
        ip4_addr_set_u32(&mask, PP_HTONL(0xFFFFFFFCUL));
        ip4_addr_set_u32(&gw, ADDR(0, 1));
        if (!netif_add(&s_nif, &ip, &mask, &gw, NULL, nif_init, tcpip_input)) {
            ESP_LOGE(TAG, "the network interface was not added");
            return ESP_FAIL;
        }
        s_nif_made = true;
    }
    if (!s_nif_made) {
        return ESP_OK;
    }
    s_nif_up = up;
    if (up) {
        netif_set_up(&s_nif);
        netif_set_link_up(&s_nif);
    }
    route_apply(NULL);
    if (!up) {
        netif_set_link_down(&s_nif);
        netif_set_down(&s_nif);
    }
    return ESP_OK;
}

// ---------------------------------------------------------------- the WiFi (the event task)
static bool wifi_has_ip(void)
{
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip;
    return sta && esp_netif_is_netif_up(sta) && esp_netif_get_ip_info(sta, &ip) == ESP_OK && ip.ip.addr;
}

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    const bool ip = base == IP_EVENT && id == IP_EVENT_STA_GOT_IP;
    if (ip == s_wifi_ip) {
        return;  // (the tries of a WiFi connection: one STA_DISCONNECTED after the other)
    }
    s_wifi_ip = ip;
    ESP_LOGI(TAG, "the WiFi %s", ip ? "has an IP" : "has no IP");
    esp_netif_tcpip_exec(route_apply, NULL);
    s_state_due = true;
    kick();
}

// the network stack of ESP-IDF and the events of the WiFi (at the first stream: the tcpip task can be off before)
static void net_init(void)
{
    if (s_events) {
        return;
    }
    esp_netif_init();
    const esp_err_t e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "no event loop: %s", esp_err_to_name(e));
        return;
    }
    s_wifi_ip = wifi_has_ip();
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, on_wifi, NULL);
    esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_wifi, NULL);
    esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_STOP, on_wifi, NULL);
    s_events = true;
}

// the web server answers on the link too (with no WiFi it may not run yet; the app task)
static void web_on(void)
{
    if (!web_server_handle()) {
        const esp_err_t e = web_server_start();
        ESP_LOGI(TAG, "the web server for 10.77.0.2: %s", esp_err_to_name(e));
    }
}

// ---------------------------------------------------------------- the stream (the host task)
// the frames of a new stream: HELLO, then STATE
static void stream_start(void)
{
    static const uint8_t HELLO[2] = {BNW_VERSION, 0};
    net_init();
    xSemaphoreTake(s_qlock, portMAX_DELAY);
    bnw_ring_clear(&s_q);
    bnw_ring_frame(&s_q, BNW_HELLO, HELLO, sizeof HELLO);
    s_run = true;
    xSemaphoreGive(s_qlock);
    s_sent_app[0] = 0;
    s_sent_wifi = !s_wifi_ip;  // (so that the pump sends STATE now)
    s_state_due = true;
    ESP_LOGI(TAG, "conn %d: the stream starts (HELLO)", s_conn);
    pump();
}

static void link_set(bool up)
{
    if (up == s_up) {
        return;
    }
    s_up = up;
    esp_netif_tcpip_exec(nif_set, up ? (void *)1 : NULL);
    ESP_LOGI(TAG, "the link is %s; internal RAM %u free (%u min)", up ? "UP: 10.77.0.2" : "down",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (up) {
        app_task_call(web_on);
    }
}

// the relay stops (BYE one way or the other): the stream of the board ends after BYE
static void relay_stop(bool bye)
{
    xSemaphoreTake(s_qlock, portMAX_DELAY);
    if (bye) {
        bnw_ring_frame(&s_q, BNW_BYE, NULL, 0);  // (a control frame: the reserve of the queue keeps room for it)
    }
    s_run = false;
    xSemaphoreGive(s_qlock);
    link_set(false);
    active_set(false);
    ble_timer_stop(&s_idle_t);
    speed(false);
}

static void on_hello(void *ctx, bool again)
{
    (void)ctx;
    ESP_LOGI(TAG, "a %sHELLO of the phone: a new stream", again ? "new " : "");
    active_set(false);  // (the phone says it again after its HELLO)
    stream_start();
    link_set(true);
}

static void on_ip(void *ctx, const uint8_t *pkt, int n)
{
    (void)ctx;
    s_n_rx_ip++;
    ip_frame();
    struct pbuf *p = s_up ? pbuf_alloc(PBUF_RAW, (u16_t)n, PBUF_RAM) : NULL;
    if (!p) {
        s_n_rx_drop++;
        return;
    }
    pbuf_take(p, pkt, (u16_t)n);
    if (s_nif.input(p, &s_nif) != ERR_OK) {
        pbuf_free(p);
        s_n_rx_drop++;  // (the mailbox of the tcpip task is full)
    }
}

static void on_stop(void *ctx, bool bye)
{
    (void)ctx;
    ESP_LOGW(TAG, "the relay stops: %s", bye ? "a protocol error (BYE to the phone)" : "the phone sent BYE");
    relay_stop(bye);
    pump();
}

static void on_active(void *ctx, bool on)
{
    (void)ctx;
    active_set(on);
}

static const bnw_rx_ops_t RX_OPS = {.hello = on_hello, .ip = on_ip, .stop = on_stop, .active = on_active};

// the end of the session: the subscription or the link went
static void sess_end(const char *why)
{
    ESP_LOGI(TAG, "conn %d: the session ends (%s)", s_conn, why);
    relay_stop(false);
    xSemaphoreTake(s_qlock, portMAX_DELAY);
    bnw_ring_clear(&s_q);
    xSemaphoreGive(s_qlock);
    s_sub = false;
    s_conn = CONN_NONE;
    __atomic_store_n(&s_blocked, 0, __ATOMIC_RELEASE);
}

static bool peer_ok(uint16_t conn)
{
    struct ble_gap_conn_desc d;
    if (ble_gap_conn_find(conn, &d) != 0 || !d.sec_state.encrypted || !d.sec_state.bonded) {
        return false;
    }
#if CONFIG_TFN_BLE_NET_TEST_ANY_BOND
    return true;  // (a test build: any bonded central)
#else
    return ios_link_is_peer(d.peer_id_addr.val);
#endif
}

static void on_subscribe(const struct ble_gap_event *ev)
{
    const uint16_t c = ev->subscribe.conn_handle;
    if (!ev->subscribe.cur_notify) {
        if (c == s_conn) {
            sess_end("it left tx");
        }
        return;
    }
    if (!peer_ok(c)) {
        ESP_LOGW(TAG, "conn %d subscribed to tx: not the bonded iPhone on an encrypted link, ignored", c);
        return;
    }
    if (s_conn != CONN_NONE && s_conn != c) {
        sess_end("another central subscribed");
    }
    if (s_conn != c) {
        s_tuned = s_phy_wait = false;
    }
    s_conn = c;
    s_sub = true;
    bnw_rx_init(&s_rx, &RX_OPS);
    ESP_LOGI(TAG, "conn %d: subscribed to tx (%s): its HELLO starts the stream", c,
             ev->subscribe.reason == BLE_GAP_SUBSCRIBE_REASON_RESTORE ? "restored" : "new");
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    struct ble_gap_conn_desc d;
    switch (ev->type) {
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (ev->subscribe.attr_handle == s_val_tx) {
            on_subscribe(ev);
        }
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        if (ev->disconnect.conn.conn_handle == s_conn) {
            s_busy = false;  // (the link is gone: no request)
            sess_end("disconnected");
        }
        return 0;
    case BLE_GAP_EVENT_MTU:
        if (ev->mtu.conn_handle == s_conn) {
            ESP_LOGI(TAG, "MTU %d", ev->mtu.value);
        }
        return 0;
    case BLE_GAP_EVENT_PHY_UPDATE_COMPLETE:
        if (ev->phy_updated.conn_handle == s_conn) {
            ESP_LOGI(TAG, "PHY tx %d rx %d (status 0x%x)", ev->phy_updated.tx_phy, ev->phy_updated.rx_phy,
                     ev->phy_updated.status);
            if (s_phy_wait) {
                s_phy_wait = false;
                interval();
            }
        }
        return 0;
    case BLE_GAP_EVENT_CONN_UPDATE:
        if (ev->conn_update.conn_handle == s_conn && ble_gap_conn_find(s_conn, &d) == 0) {
            ESP_LOGI(TAG, "connection interval %d.%02d ms, latency %d", d.conn_itvl * 5 / 4, d.conn_itvl * 125 % 100,
                     d.conn_latency);
        }
        return 0;
    default:
        return 0;
    }
}

static int access_cb(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR || attr != s_val_rx) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    if (conn != s_conn || !s_sub) {
        return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;  // (only the central of the session, after its subscription)
    }
    for (const struct os_mbuf *m = ctxt->om; m; m = SLIST_NEXT(m, om_next)) {
        bnw_rx_feed(&s_rx, m->om_data, m->om_len);
    }
    if (s_q.len) {
        pump();  // (the answers of the board, after the frames of this write)
    }
    return 0;
}

// ---------------------------------------------------------------- the notifications (the host task)
// a buffer of the pool came back (NimBLE gave the packet to the controller): the notifications that wait go on
static os_error_t pool_put(struct os_mempool_ext *mpe, void *data, void *arg)
{
    (void)arg;
    const os_error_t rc = os_memblock_put_from_cb(&mpe->mpe_mp, data);
    if (__atomic_exchange_n(&s_blocked, 0, __ATOMIC_ACQ_REL) && s_sub) {
        kick();
    }
    return rc;
}

static struct os_mbuf *note_get(void)
{
    __atomic_store_n(&s_blocked, 1, __ATOMIC_RELEASE);  // (first: a buffer that comes back meanwhile wakes the pump)
    struct os_mbuf *om = os_mbuf_get_pkthdr(&s_omp, 0);
    if (om) {
        __atomic_store_n(&s_blocked, 0, __ATOMIC_RELEASE);
        om->om_data += LEAD;
    }
    return om;
}

// STATE, when it changed since the last one (the queue is locked)
static void state_put(void)
{
    const app_t *a = app_current();
    const char *app = a && a->name ? a->name : "";
    const bool wifi = s_wifi_ip;
    if (wifi == s_sent_wifi && !strcmp(app, s_sent_app)) {
        s_state_due = false;
        return;
    }
    uint8_t p[BNW_MAX_CTRL];
    const int n = bnw_state(p, wifi, app);
    if (bnw_ring_frame(&s_q, BNW_STATE, p, (uint16_t)n)) {
        s_state_due = false;
        s_sent_wifi = wifi;
        snprintf(s_sent_app, sizeof s_sent_app, "%s", app);
        ESP_LOGI(TAG, "STATE: WiFi IP %d, app \"%s\"", wifi, app);
    }
}

static void pump(void)
{
    __atomic_store_n(&s_kicked, 0, __ATOMIC_RELEASE);
    if (__atomic_exchange_n(&s_ip_out, 0, __ATOMIC_ACQ_REL)) {
        ip_frame();
    }
    const uint16_t c = s_conn;
    if (c == CONN_NONE || !s_sub || !s_pool_ok) {
        return;
    }
    if (s_state_due && s_run) {
        xSemaphoreTake(s_qlock, portMAX_DELAY);
        state_put();
        xSemaphoreGive(s_qlock);
    }
    const int mtu = ble_att_mtu(c);
    const uint32_t max = mtu - 3 < NOTE_MAX ? (uint32_t)(mtu - 3) : NOTE_MAX;
    while (mtu > 3) {
        xSemaphoreTake(s_qlock, portMAX_DELAY);
        const uint32_t len = s_q.len < max ? s_q.len : max;
        struct os_mbuf *om = len ? note_get() : NULL;
        uint32_t k = 0;
        while (om && k < len) {
            const uint8_t *p;
            const uint32_t n = bnw_ring_seg(&s_q, k, &p);
            const uint32_t take = n < len - k ? n : len - k;
            if (os_mbuf_append(om, p, (uint16_t)take) != 0) {
                break;
            }
            k += take;
        }
        xSemaphoreGive(s_qlock);
        if (!om || k < len) {
            if (om) {
                os_mbuf_free_chain(om);  // (no room for the rest: its buffer comes back to the pool)
            }
            return;  // (the empty queue, or the pool is out: pool_put goes on)
        }
        const int rc = ble_gatts_notify_custom(c, s_val_tx, om);  // (it takes om, also at an error)
        if (rc != 0) {
            ESP_LOGW(TAG, "a notification failed: %d (the next frame or write goes on)", rc);
            return;
        }
        s_n_notes++;
        xSemaphoreTake(s_qlock, portMAX_DELAY);
        bnw_ring_drop(&s_q, len);
        xSemaphoreGive(s_qlock);
    }
}

// ---------------------------------------------------------------- the user of the stack (ble_core.c)
bool ble_net_gatt(void)
{
    s_pump_t.fn = pump;
    s_idle_t.fn = idle_end;
    ble_uuid_from_str(&s_uuid[0], SVC_UUID);
    ble_uuid_from_str(&s_uuid[1], RX_UUID);
    ble_uuid_from_str(&s_uuid[2], TX_UUID);
    memset(s_chr, 0, sizeof s_chr);
    memset(s_svc, 0, sizeof s_svc);
    s_chr[0] = (struct ble_gatt_chr_def){
            .uuid = &s_uuid[1].u,
            .access_cb = access_cb,
            .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC,
            .val_handle = &s_val_rx,
    };
    s_chr[1] = (struct ble_gatt_chr_def){
            .uuid = &s_uuid[2].u,
            .access_cb = access_cb,
            .flags = BLE_GATT_CHR_F_NOTIFY | BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC,
            .val_handle = &s_val_tx,
    };
    s_svc[0] = (struct ble_gatt_svc_def){
            .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &s_uuid[0].u, .characteristics = s_chr};
    int rc = ble_gatts_count_cfg(s_svc);
    if (rc == 0) {
        rc = ble_gatts_add_svcs(s_svc);
    }
    if (rc != 0) {
        ESP_LOGE(TAG, "the service was not added: %d", rc);
        return false;
    }
    return true;
}

void ble_net_sync(void)
{
    if (!s_qlock) {
        s_qlock = xSemaphoreCreateMutexStatic(&s_qlock_buf);
        bnw_ring_init(&s_q, s_qbuf, sizeof s_qbuf);
    }
    if (!s_pool_ok) {
        // (once: NimBLE never takes the pool back, and a buffer can still be in a queue of the host at a stop)
        s_pool_ok = os_mempool_ext_init(&s_mpe, POOL_N, POOL_BLK, s_pool_mem, "blenet") == 0 &&
                    os_mbuf_pool_init(&s_omp, &s_mpe.mpe_mp, POOL_BLK, POOL_N) == 0;
        s_mpe.mpe_put_cb = pool_put;
    }
    if (!s_listening) {
        s_listening = ble_gap_event_listener_register(&s_listener, gap_event, NULL) == 0;
    }
    if (store_get(KEY_TABLE, 0) != 1) {
        ble_svc_gatt_changed(0x0001, 0xFFFF);  // (the bonded centrals read the table again: a new service)
        store_set(KEY_TABLE, 1);
    }
    ESP_LOGI(TAG, "rx %u, tx %u (the bonded iPhone, encrypted)" TEST_NOTE, s_val_rx, s_val_tx);
}

void ble_net_stop(void)
{
    if (s_listening) {
        ble_gap_event_listener_unregister(&s_listener);
        s_listening = false;
    }
    if (s_conn != CONN_NONE) {
        s_busy = false;
        sess_end("the stack stops");
    }
}

void ble_net_app_changed(void)
{
    if (s_run) {
        s_state_due = true;
        kick();
    }
}

bool ble_net_routed(void)
{
    return s_routed;
}

bool ble_net_busy(void)
{
    return s_busy;
}

// ---------------------------------------------------------------- the console
static void http_get(const char *url)
{
    esp_http_client_config_t cfg = {.url = url, .timeout_ms = 10000};
    esp_http_client_handle_t h = esp_http_client_init(&cfg);
    if (!h) {
        ESP_LOGW(TAG, "get: no client");
        return;
    }
    char b[96];
    esp_err_t e = esp_http_client_open(h, 0);
    int st = -1, n = 0, total = 0;
    if (e == ESP_OK) {
        esp_http_client_fetch_headers(h);
        st = esp_http_client_get_status_code(h);
        while ((n = esp_http_client_read(h, b, sizeof b - 1)) > 0) {
            if (!total) {
                b[n] = 0;
                for (int i = 0; i < n; i++) {
                    b[i] = b[i] < 32 || b[i] > 126 ? '.' : b[i];
                }
                ESP_LOGI(TAG, "get: %s", b);
            }
            total += n;
        }
    }
    ESP_LOGI(TAG, "get %s: %s, status %d, %d bytes", url, esp_err_to_name(e), st, total);
    esp_http_client_cleanup(h);
}

void ble_net_console(const char *a, const char *b)
{
    if (a && !strcmp(a, "get") && b) {
        http_get(b);
        return;
    }
    const struct netif *d = netif_default;
    char dns[16];
    ipaddr_ntoa_r(dns_getserver(0), dns, sizeof dns);
    ESP_LOGI(TAG, "conn %d, subscribed %d, stream %d, link %s, fast %d, active %d; WiFi IP %d; default %c%c, DNS %s",
             s_conn, s_sub, s_run, s_up ? "UP" : "down", s_busy, s_active, s_wifi_ip, d ? d->name[0] : '-',
             d ? d->name[1] : '-', dns);
    ESP_LOGI(TAG, "IP frames in %lu (dropped %lu), out %lu (dropped %lu), notifications %lu, queue %lu bytes",
             (unsigned long)s_n_rx_ip, (unsigned long)s_n_rx_drop, (unsigned long)s_n_tx_ip, (unsigned long)s_n_tx_drop,
             (unsigned long)s_n_notes, (unsigned long)s_q.len);
    ESP_LOGI(TAG, "internal RAM %u free (%u min); usage: ble net [get http://host/path]",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
}
#endif  // CONFIG_TFN_BLE_NET
