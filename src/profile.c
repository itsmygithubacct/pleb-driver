#include "pleb_driver.h"
#include "kilix_state.h"
#include "kilix_state_codec.h"

#include <stdlib.h>
#include <string.h>
#include <sys/file.h>

/* Keep the tour separate from every earlier installation. A missing store
 * is writable. Anything unreadable or from another version stays intact. */
enum { VERSION = 1, CAPACITY = 256 };
static kilixstate_store store;
static bool opened;
static uint8_t original[CAPACITY];
static size_t original_size;

void profile_defaults(Profile *p)
{
    *p = (Profile){.level = SPORT};
    for (int i = 0; i < OPTIONS; ++i) p->option[i] = settings[i].initial;
}

static size_t encode(const Profile *p, uint8_t *buf)
{
    kilixstate_writer w;
    kilixstate_writer_init(&w, buf, CAPACITY);
    kilixstate_write_u32(&w, VERSION);
    kilixstate_write_u8(&w, (uint8_t)p->level);
    kilixstate_write_u8(&w, (uint8_t)p->paint);
    for (int i = 0; i < OPTIONS; ++i)
        kilixstate_write_u8(&w, (uint8_t)p->option[i]);
    for (int m = 0; m < MODES; ++m) {
        for (int l = 0; l < LEVELS; ++l) {
            const Record *r = &p->records[m][l];
            kilixstate_write_i32(&w, r->score);
            kilixstate_write_i32(&w, r->meters);
            kilixstate_write_i32(&w, r->time);
        }
    }
    kilixstate_write_i32(&w, p->bestChain);
    kilixstate_write_i32(&w, p->bestAir);
    kilixstate_write_i32(&w, p->finishes);
    return kilixstate_writer_result(&w) == KILIXSTATE_CODEC_OK ?
        kilixstate_writer_size(&w) : 0;
}

static bool number(kilixstate_reader *r, int *out)
{
    int32_t n;
    if (!kilixstate_read_i32(r, &n) || n < 0 || n > MAX_RECORD) return false;
    *out = n;
    return true;
}

static bool decode(Profile *p)
{
    kilixstate_reader r;
    kilixstate_reader_init(&r, original, original_size);
    uint32_t version;
    uint8_t byte;
    if (!kilixstate_read_u32(&r, &version) || version != VERSION ||
        !kilixstate_read_u8(&r, &byte) || byte >= LEVELS) return false;
    p->level = (Level)byte;
    if (!kilixstate_read_u8(&r, &byte) || byte >= PAINTS) return false;
    p->paint = byte;
    for (int i = 0; i < OPTIONS; ++i) {
        if (!kilixstate_read_u8(&r, &byte) || byte > settings[i].limit) return false;
        p->option[i] = byte;
    }
    for (int m = 0; m < MODES; ++m) {
        for (int l = 0; l < LEVELS; ++l) {
            Record *rec = &p->records[m][l];
            if (!number(&r, &rec->score) || !number(&r, &rec->meters) ||
                !number(&r, &rec->time)) return false;
            if (m == TOUR && rec->meters > TOUR_METERS) return false;
            if (m == ENDLESS && rec->time != 0) return false;
        }
    }
    return number(&r, &p->bestChain) && number(&r, &p->bestAir) &&
           number(&r, &p->finishes) && kilixstate_reader_require_finished(&r);
}

void profile_open(void)
{
    kilixstate_options opts;
    kilixstate_options_init(&opts);
    opts.app_id = "pleb-driver-tour";
    opts.filename = "profile-v1.state";
    opts.max_payload = CAPACITY;
    opts.base_directory = getenv("PLEB_DRIVER_PROFILE");
    G.readOnly = true;
    /* An explicit but empty override must not select the regular store. */
    if (opts.base_directory && opts.base_directory[0] != '/') return;
    if (kilixstate_store_init(&store, &opts) != KILIXSTATE_OK) return;
    opened = true;
    bool locked = flock(store.directory_fd, LOCK_EX | LOCK_NB) == 0;
    kilixstate_result result = kilixstate_load(&store, original, CAPACITY, &original_size);
    if (result == KILIXSTATE_OK) {
        Profile candidate = {0};
        if (!decode(&candidate)) return;
        G.profile = candidate;
        if (!paint_open(candidate.paint)) G.profile.paint = 0;
    } else if (result != KILIXSTATE_NOT_FOUND) return;
    G.readOnly = !locked;
}

void profile_flush(void)
{
    if (!opened || !G.dirty || G.readOnly) return;
    uint8_t buf[CAPACITY];
    size_t size;
    kilixstate_result result = kilixstate_load(&store, buf, sizeof buf, &size);
    /* A second writer, backup restore or deletion takes precedence. */
    if (result != (original_size ? KILIXSTATE_OK : KILIXSTATE_NOT_FOUND) ||
        size != original_size || memcmp(buf, original, size) != 0) {
        G.readOnly = true;
        return;
    }
    size = encode(&G.profile, buf);
    if (!size || kilixstate_save(&store, buf, size) != KILIXSTATE_OK) {
        G.readOnly = true;
        return;
    }
    memcpy(original, buf, size);
    original_size = size;
    G.dirty = false;
}

void profile_close(void)
{
    if (!opened) return;
    profile_flush();
    kilixstate_store_close(&store);
    opened = false;
}
