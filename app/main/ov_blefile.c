/* openvelo: see ov_blefile.h. The host task only copies what arrives into a box; a task of its own does the rest, so
 * the card never holds up the notifications. SPDX-License-Identifier: GPL-3.0-or-later */
#ifdef OV_BLE
#include <stdatomic.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/message_buffer.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "ant.h"
#include "gps.h"
#include "l10n.h"
#include "ov_blefile.h"
#include "ov_files.h"
#include "ov_live.h"
#include "ov_net.h"
#include "ov_store.h"
#include "ov_upload_name.h"
#include "ride.h"
#include "stats.h"
#include "tracklog.h"
#include "trip.h"
#include "ui.h"
#include "ui_port.h"
#include "usb_msc.h"
#include "utc.h"

/* 4aa76dcc-77af-48f5-96c3-fc9a83bb9041, then ...42 Info, ...43 Control, ...44 Data; little-endian byte order */
#define FILES_UUID(last) BLE_UUID128_INIT(last, 0x90, 0xbb, 0x83, 0x9a, 0xfc, 0xc3, 0x96, 0xf5, 0x48, 0xaf, 0x77, 0xcc, 0x6d, 0xa7, 0x4a)
const ble_uuid128_t ov_blefile_service = FILES_UUID(0x41);
static const ble_uuid128_t UUID_INFO = FILES_UUID(0x42), UUID_CONTROL = FILES_UUID(0x43), UUID_DATA = FILES_UUID(0x44);

#define BOX_SIZE   8192    /* a whole window of the smallest packets */
#define STACK_SIZE 8192
#define MSG_MAX    256
#define SPARE_BUFS 12      /* radio buffers left to the notifications */

enum { IS_CONTROL, IS_DATA };   /* first byte in the box; the second is the link it came from */

static const char *TAG = "blefile";
static MessageBufferHandle_t s_box;
static SemaphoreHandle_t s_lock;
static uint16_t s_h_control, s_h_data;
static volatile uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static atomic_uchar s_link;
static atomic_bool s_hold, s_busy;
static atomic_int s_live_ask = -1;   /* what the app has asked for, taken by the main loop; -1: nothing new, -2: the phone has gone */

/* ---- what ov_files.c asks for ---- */

static ov_files_result_t state(void)
{
    if (ride_mode() != RIDE_IDLE) return OV_FILES_RIDING;
    ov_net_user_t net = ov_net_user();
    if (atomic_load(&s_hold) || usb_msc_active() || net == OV_NET_PHONE || net == OV_NET_MAPS) return OV_FILES_BUSY;
    return atomic_load(&s_busy) || ov_store_ready() ? OV_FILES_OK : OV_FILES_STORAGE;   /* the card is asked only at the start */
}

static bool routes_ready(void) { return ov_store_dir(OV_ROUTES_DIR); }
static const char *fallback(void) { return l10n_current() == LANG_IT ? "percorso" : "route"; }

static bool notify(uint16_t handle, const uint8_t *msg, size_t len)
{
    uint16_t conn = s_conn;
    if (conn == BLE_HS_CONN_HANDLE_NONE) return false;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(msg, (uint16_t)len);
    return om && ble_gatts_notify_custom(conn, handle, om) == 0;   /* it frees the buffer in any case */
}

static bool data(const uint8_t *msg, size_t len) { return os_msys_num_free() > SPARE_BUFS && notify(s_h_data, msg, len); }

static void control(const uint8_t *msg, size_t len)
{
    unsigned char link = atomic_load(&s_link);
    for (int i = 0; i < 200 && link == atomic_load(&s_link); i++) {
        if (notify(s_h_control, msg, len)) return;
        vTaskDelay(1);
    }
    ESP_LOGW(TAG, "an answer could not be sent");
}

static size_t packet(void)
{
    uint16_t mtu = ble_att_mtu(s_conn);
    return mtu > 3 ? mtu - 3 : 0;   /* 3: header of a notification */
}

static const ov_files_io_t k_io = {
    .rides = OV_RIDES_DIR, .routes = OV_ROUTES_DIR, .part = OV_ROUTES_DIR "/ble.part",
    .state = state, .routes_ready = routes_ready, .control = control, .data = data, .packet = packet, .fallback = fallback,
};

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* ---- the ride, while it goes on ---- */

static int stat_now(stat_id_t id)
{
    stat_values_t v;
    stats_get(id, &v);
    return v.valid && v.live ? (int)(v.cur + 0.5f) : -1;
}

/* Only to a phone that has asked, which it can do only when paired with the code: the position is nobody else's business. */
void ov_blefile_live_tick(void)
{
    static ov_live_clock_t clock;
    static uint32_t start;
    ride_mode_t mode = ride_mode();
    ov_live_t l = { .state = mode == RIDE_IDLE ? OV_LIVE_IDLE : mode == RIDE_PAUSED ? OV_LIVE_PAUSED : OV_LIVE_RIDING };
    utc_now(&l.now);
    if (mode == RIDE_IDLE) start = 0;
    else if (!start && l.now) start = l.now - stats_elapsed_ms() / 1000;
    l.start = start;

    int ask = atomic_exchange(&s_live_ask, -1);
    if (ask == -2) clock = (ov_live_clock_t){ 0 };
    else if (ask >= 0) ov_live_ask(&clock, (uint8_t)ask);
    uint32_t now = now_ms();
    if (!ov_live_due(&clock, l.state, now) || os_msys_num_free() <= SPARE_BUFS) return;   /* no room: at the next turn */

    if (mode != RIDE_IDLE) {
        gps_fix_t fix;
        gps_get(&fix);
        ant_sensors_t ant;
        ant_get(&ant);
        bool fresh = fix.valid && now - fix.last_rx_ms < 5000;
        l.pos = fresh;
        l.lat = fix.lat;
        l.lon = fix.lon;
        l.kmh = ant_live(ANT_DEV_SPEED, ANT_DEV_SPD_CAD) ? ant.speed_kmh : fresh ? fix.speed_kmh : 0;
        stat_values_t alt;
        stats_get(STAT_ALTITUDE, &alt);
        l.has_alt = alt.valid && alt.live;
        l.alt_m = alt.cur;
        l.metres = trip_distance_m();
        l.moving_s = stats_session_ms() / 1000;
        l.ascent_m = tracklog_ascent_m();
        l.hr = stat_now(STAT_HR);
        l.power = stat_now(STAT_POWER);
        l.cadence = stat_now(STAT_CADENCE);
    }
    uint8_t m[2 + OV_LIVE_SIZE] = { OV_LIVE_TELL, 0 };
    ov_live_pack(m + 2, &l);
    if (notify(s_h_control, m, sizeof m)) ov_live_sent(&clock, l.state, now);
}

/* ---- the task ---- */

static void task(void *arg)
{
    (void)arg;
    unsigned char link = 0;
    bool again = false;
    for (;;) {
        uint8_t m[MSG_MAX];
        size_t n = xMessageBufferReceive(s_box, m, sizeof m, again ? 0 : atomic_load(&s_busy) ? 1 : portMAX_DELAY);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (link != atomic_load(&s_link)) {
            link = atomic_load(&s_link);
            ov_files_drop();
        }
        bool live = n == 5 && m[1] == link && m[0] == IS_CONTROL && m[2] == OV_LIVE_ASK;   /* also in a ride, and beside a transfer */
        if (live) {
            const uint8_t yes[] = { OV_LIVE_ASK, m[3], 0 };
            control(yes, sizeof yes);
            atomic_store(&s_live_ask, m[4]);
        } else if (n > 2 && m[1] == link) (m[0] == IS_DATA ? ov_files_on_data : ov_files_on_control)(m + 2, n - 2, now_ms());
        atomic_store(&s_busy, ov_files_active());
        again = ov_files_step(now_ms());
        bool busy = ov_files_active(), ended = atomic_exchange(&s_busy, busy) && !busy;
        xSemaphoreGive(s_lock);
        if (ended)
            ESP_LOGI(TAG, "transfer over (stack free min %u, internal RAM free %u, lowest %u)", (unsigned)uxTaskGetStackHighWaterMark(NULL),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
        char name[OV_ROUTE_FILE_MAX];
        if (ov_files_take_route(name, sizeof name)) {   /* without s_lock: the screen task may be waiting for it in ov_blefile_hold() */
            ui_lock();
            ui_toast_icon(UI_TOAST_OK, "Percorso ricevuto");
            ui_unlock();
        }
    }
}

void ov_blefile_init(void)
{
    ov_files_init(&k_io);
    s_lock = xSemaphoreCreateMutex();
    static StaticMessageBuffer_t box;   /* its lock stays in internal RAM, only the bytes go out */
    uint8_t *mem = heap_caps_malloc(BOX_SIZE, MALLOC_CAP_SPIRAM);
    s_box = mem ? xMessageBufferCreateStatic(BOX_SIZE, mem, &box) : NULL;
    if (s_lock && s_box && xTaskCreateWithCaps(task, "blefile", STACK_SIZE, NULL, 3, NULL, MALLOC_CAP_SPIRAM) == pdPASS) return;
    ESP_LOGW(TAG, "no memory: the phone app will not work");
    s_box = NULL;
    heap_caps_free(mem);
}

bool ov_blefile_busy(void) { return atomic_load(&s_busy); }

void ov_blefile_hold(bool on)
{
    atomic_store(&s_hold, on);
    if (!on || !s_box) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    ov_files_drop();
    xSemaphoreGive(s_lock);
}

/* ---- host task ---- */

void ov_blefile_unlinked(void)
{
    s_conn = BLE_HS_CONN_HANDLE_NONE;
    atomic_fetch_add(&s_link, 1);
    atomic_store(&s_live_ask, -2);
}

static int read_info(struct os_mbuf *om)
{
    uint8_t m[6 + 32] = { OV_FILES_VER, (uint8_t)state() };
    for (int i = 0; i < 4; i++) m[2 + i] = (uint8_t)(OV_FILES_MAX_ROUTE >> (8 * i));
    const char *v = esp_app_get_description()->version;
    size_t n = strnlen(v, sizeof m - 6);
    memcpy(m + 6, v, n);
    return os_mbuf_append(om, m, (uint16_t)(6 + n)) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int on_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) return read_info(ctxt->om);
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;
    uint8_t m[MSG_MAX];
    uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
    if (len < 1 || len > sizeof m - 2) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    s_conn = conn;
    m[0] = attr == s_h_data ? IS_DATA : IS_CONTROL;
    m[1] = atomic_load(&s_link);
    if (os_mbuf_copydata(ctxt->om, 0, len, m + 2)) return BLE_ATT_ERR_UNLIKELY;
    return s_box && xMessageBufferSend(s_box, m, len + 2u, 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

#define WITH_CODE (BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN)   /* AUTHEN: paired with the code */
const struct ble_gatt_chr_def ov_blefile_chars[] = {
    { .uuid = &UUID_INFO.u, .access_cb = on_access, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN },
    { .uuid = &UUID_CONTROL.u, .access_cb = on_access, .val_handle = &s_h_control, .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_NOTIFY | WITH_CODE },
    { .uuid = &UUID_DATA.u, .access_cb = on_access, .val_handle = &s_h_data, .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_NOTIFY | WITH_CODE },
    { 0 }
};
#endif
