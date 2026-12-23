// THE FILTER OF THE IPHONE NOTICES AND THE DO NOT DISTURB WINDOW (CONFIG_TFN_NOTIFY_FILTER; notify.c includes this
// file). The list of the apps that sent notices (bundle id, name, count, last time, filter: notify_filter_core.h) is
// in PSRAM and in the file NF_FILE; a change marks the notices dirty, so the save of notify_tick writes it too. The
// window is the store key "nt_dndw" (a window saved by the older firmware as the preset "nt_dnd" becomes the same
// window at the start). Nothing here runs on a clock: the window is read when a notice comes.

#define NF_FILE STORAGE_ROOT "/notify_apps.bin"

typedef struct {
    char magic[4];
    uint16_t size, max;  // sizeof nf_app_t, NF_MAX (a change: the file is not read)
    uint32_t n, clock;
} nfhead_t;

static nf_list_t *s_nf;  // PSRAM
static bool s_nf_dirty;
static int jstr(char *o, int max, const char *s);

static void nf_load(void)
{
    s_nf = heap_caps_calloc(1, sizeof *s_nf, MALLOC_CAP_SPIRAM);
    uint8_t *b = s_nf ? heap_caps_malloc(sizeof(nfhead_t) + sizeof s_nf->a, MALLOC_CAP_SPIRAM) : NULL;
    size_t got = 0;
    if (b && storage_read(NF_FILE, b, sizeof(nfhead_t) + sizeof s_nf->a, &got) && got >= sizeof(nfhead_t)) {
        nfhead_t h;
        memcpy(&h, b, sizeof h);
        if (!memcmp(h.magic, "NFA1", 4) && h.size == sizeof(nf_app_t) && h.max == NF_MAX && h.n <= NF_MAX &&
            got == sizeof h + h.n * sizeof(nf_app_t)) {
            memcpy(s_nf->a, b + sizeof h, h.n * sizeof(nf_app_t));
            s_nf->n = (int)h.n;
            s_nf->clock = h.clock;
            for (int i = 0; i < s_nf->n; i++) {
                s_nf->a[i].id[NF_ID - 1] = s_nf->a[i].name[NF_NAME - 1] = 0;
                if (s_nf->a[i].f > NF_OFF) {
                    s_nf->a[i].f = NF_ON;
                }
            }
        } else {
            ESP_LOGW(TAG, "%s is not of this firmware: no list of the apps", NF_FILE);
        }
    }
    heap_caps_free(b);
    // the preset of the older firmware becomes its window (one time)
    nf_dnd_t w;
    if (!nf_dnd_unpack(store_get("nt_dndw", 0), &w)) {
        w = nf_dnd_from_preset(store_get("nt_dnd", 0));
        store_set("nt_dndw", nf_dnd_pack(&w));
    }
}

static void nf_dirty(void)  // (under the lock)
{
    s_nf_dirty = true;
    s_dirty = true;
    s_dirty_at = mono_ms();
}

// file_save(): the list too, when it changed
static void nf_save(void)
{
    if (!s_nf) {
        return;
    }
    const size_t max = sizeof(nfhead_t) + sizeof s_nf->a;
    uint8_t *b = heap_caps_malloc(max, MALLOC_CAP_SPIRAM);
    if (!b) {
        return;
    }
    LOCK();
    const bool due = s_nf_dirty;
    const nfhead_t h = {{'N', 'F', 'A', '1'}, sizeof(nf_app_t), NF_MAX, (uint32_t)s_nf->n, s_nf->clock};
    const size_t n = sizeof h + (size_t)s_nf->n * sizeof(nf_app_t);
    memcpy(b, &h, sizeof h);
    memcpy(b + sizeof h, s_nf->a, (size_t)s_nf->n * sizeof(nf_app_t));
    s_nf_dirty = false;
    UNLOCK();
    if (due && !storage_write(NF_FILE, b, n)) {
        ESP_LOGW(TAG, "could not write %s", NF_FILE);
    }
    heap_caps_free(b);
}

int notify_app_seen(const char *id, const char *name, bool count)
{
    if (!s_nf || !id) {
        return NF_ON;
    }
    const time_t t = time(NULL);
    LOCK();
    const int f = nf_seen(s_nf, id, name, count, t > 1700000000 ? (uint32_t)t : 0);
    nf_dirty();
    UNLOCK();
    return f;
}

bool notify_app_name(const char *id, char *out, int n)
{
    if (!s_nf || !id || n <= 0) {
        return false;
    }
    LOCK();
    const int i = nf_find(s_nf, id);
    const bool ok = i >= 0 && s_nf->a[i].name[0];
    if (ok) {
        snprintf(out, (size_t)n, "%s", s_nf->a[i].name);
    }
    UNLOCK();
    return ok;
}

bool notify_app_set(const char *id, int f)
{
    if (!s_nf) {
        return false;
    }
    LOCK();
    const bool ok = nf_set(s_nf, id, f);
    if (ok) {
        nf_dirty();
    }
    UNLOCK();
    if (ok) {
        ESP_LOGI(TAG, "the iPhone app %s: %s", id, nf_name_of(f));
    }
    return ok;
}

bool notify_app_remove(const char *id)
{
    if (!s_nf || !nf_id_ok(id)) {
        return false;
    }
    LOCK();
    const bool had = nf_remove(s_nf, id);
    if (had) {
        nf_dirty();
    }
    UNLOCK();
    if (had) {
        ESP_LOGI(TAG, "the iPhone app %s: out of the list", id);
    }
    return true;
}

int notify_phone_apps(nf_app_t *out)
{
    if (!s_nf) {
        return 0;
    }
    uint8_t order[NF_MAX];
    LOCK();
    const int n = nf_order(s_nf, order);
    for (int i = 0; i < n; i++) {
        out[i] = s_nf->a[order[i]];
    }
    UNLOCK();
    return n;
}

// the list as a JSON array, the most recently used app first
int notify_apps_json(char *o, int max)
{
    int k = snprintf(o, (size_t)max, "[");
    if (!s_nf) {
        return k + snprintf(o + k, (size_t)(max - k), "]");
    }
    uint8_t order[NF_MAX];
    LOCK();
    const int n = nf_order(s_nf, order);
    for (int i = 0; i < n && k < max - 200; i++) {
        const nf_app_t *a = &s_nf->a[order[i]];
        k += snprintf(o + k, (size_t)(max - k), "%s{\"id\":", i ? "," : "");
        k += jstr(o + k, max - k, a->id);
        k += snprintf(o + k, (size_t)(max - k), ",\"name\":");
        k += jstr(o + k, max - k, a->name);
        k += snprintf(o + k, (size_t)(max - k), ",\"n\":%lu,\"last\":%lu,\"f\":\"%s\"}", (unsigned long)a->n,
                      (unsigned long)a->last, nf_name_of(a->f));
    }
    UNLOCK();
    k += snprintf(o + k, (size_t)(max - k), "]");
    return k < max ? k : max - 1;
}

void notify_dnd_get(nf_dnd_t *w)
{
    if (!nf_dnd_unpack(store_get("nt_dndw", 0), w)) {
        *w = nf_dnd_from_preset(store_get("nt_dnd", 0));
    }
}

void notify_dnd_set(const nf_dnd_t *w)
{
    store_set("nt_dndw", nf_dnd_pack(w));
    ESP_LOGI(TAG, "do not disturb: %s %02d:%02d - %02d:%02d", w->on ? "on" : "off", w->from / 60, w->from % 60,
             w->to / 60, w->to % 60);
}

int notify_dnd_json(char *o, int max)
{
    nf_dnd_t w;
    notify_dnd_get(&w);
    return snprintf(o, (size_t)max, "{\"on\":%s,\"from\":%d,\"to\":%d}", w.on ? "true" : "false", w.from, w.to);
}
