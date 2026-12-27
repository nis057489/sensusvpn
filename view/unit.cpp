/* unit.cpp - what only the view can get from the unit, passed on to the service through the block in core/link.h:
 * where the car is, and the other way what the collapsed tile shows.
 *
 * All of it was read from the 3.2's own QtVictoriaIF.dll, its position interface works in a car. Every
 * function is looked up while running; without it the app cannot tell that the car comes home. */
#include "view.h"
#include "../core/link.h"

static link_block *g_link;
static WeatherShell *g_shell;

/* ---- the position --------------------------------------------------------------------------- */

/* QVICIFLocation calls this object back from a thread of its own: a pointer to { destructor, the position }. The position
 * comes by value, 24 bytes, of which the first two words are used here: longitude and latitude in thousandths of an
 * arcsecond. After it the satellites, which nobody here needs. */
static volatile int fix_lon, fix_lat;
static volatile unsigned fix_seq;                        /* odd while the two are written */
static void loc_gone(void *) {}
static void loc_fix(void *, int lon, int lat, unsigned, unsigned, unsigned, unsigned, const void *, int)
{
  unsigned s = fix_seq;
  LINK_STORE(fix_seq, s + 1);
  fix_lon = lon; fix_lat = lat;
  LINK_STORE(fix_seq, s + 2);
}
static void *const loc_vtable[2] = { (void *)loc_gone, (void *)loc_fix };
static struct { void *const *vtable; } loc_callback = { loc_vtable };

static struct {
  void *(*instance)();
  void (*initialize)(void *);
  int (*set_on)(void *, void *callback);
  int (*set_off)(void *);
  int (*request)(void *, int start);
} loc;
static bool gps_on;

static void gps(HANDLE m, bool on)
{
  if (on == gps_on) return;
  gps_on = on;
  void *o = loc.request ? loc.instance() : 0;
  if (on && !o && m) {
    *(void **)&loc.instance = GetProcAddressW(m, L"?GetInstance@QVICIFLocation@@SAPAV1@XZ");
    *(void **)&loc.initialize = GetProcAddressW(m, L"?Initialize@QVICIFLocation@@QAAXXZ");
    *(void **)&loc.set_on = GetProcAddressW(m, L"?SetOnEventCallback@QVICIFLocation@@QAA_NPAVAbstractQVICIFLocationCallback@@@Z");
    *(void **)&loc.set_off = GetProcAddressW(m, L"?SetOffEventCallback@QVICIFLocation@@QAA_NXZ");
    *(void **)&loc.request = GetProcAddressW(m, L"?RequestGNSSData@QVICIFLocation@@QBA_N_N@Z");
    if (!loc.instance || !loc.initialize || !loc.set_on || !loc.set_off) loc.request = 0;
    o = loc.request ? loc.instance() : 0;
  }
  if (!o) { ihu_log(L"[gps] this unit does not have it"); LINK_STORE(g_link->gps_state, GPS_MISSING); return; }
  if (on) {
    loc.initialize(o);                                   /* does nothing the second time */
    int set = loc.set_on(o, &loc_callback) & 0xff, asked = loc.request(o, 1) & 0xff;
    ihu_log(L"[gps] asked for the position: %d %d", set, asked);
    LINK_STORE(g_link->gps_state, set && asked ? GPS_ASKED : GPS_MISSING);
  } else {
    int stopped = loc.request(o, 0) & 0xff, off = loc.set_off(o) & 0xff;
    ihu_log(L"[gps] no longer wanted: %d %d", stopped, off);
    LINK_STORE(g_link->gps_state, GPS_OFF);
  }
}

/* ---- the tile, and all of it twice a second ------------------------------------------------------ */

static void tile()
{
  static unsigned seen;
  char text[64], icon[40];
  wchar_t wt[64], wi[40];
  unsigned s = LINK_LOAD(g_link->tile_seq);
  int i;
  if (s == seen || (s & 1)) return;
  for (i = 0; i < 64; i++) text[i] = g_link->tile_text[i];
  for (i = 0; i < 40; i++) icon[i] = g_link->tile_icon[i];
  if (LINK_LOAD(g_link->tile_seq) != s) return;           /* written meanwhile: the next time */
  text[63] = icon[39] = 0;
  seen = s;
  if (MultiByteToWideChar(65001, 0, text, -1, wt, 64) <= 0) wt[0] = 0;
  for (i = 0; icon[i]; i++) wi[i] = (wchar_t)icon[i];
  wi[i] = 0;
  shell_tile(g_shell, wt, wi);
}

class UnitPump : public QObject {
public:
  explicit UnitPump(HANDLE m) : QObject(0), dll(m) {}
  const QMetaObject *metaObject() const override { return qobject_meta_import; }   /* no signals or slots of its own */
protected:
  void timerEvent(QTimerEvent *) override
  {
    gps(dll, LINK_LOAD(g_link->gps_want) != 0);
    unsigned s = LINK_LOAD(fix_seq);
    if (gps_on && s && !(s & 1) && s != passed) {
      int lon = fix_lon, lat = fix_lat;
      if (LINK_LOAD(fix_seq) == s) {
        passed = s;
        unsigned q = g_link->gps_seq | 1;                /* also when a view before this one ended while writing */
        LINK_STORE(g_link->gps_seq, q);
        g_link->gps_lat = lat; g_link->gps_lon = lon;
        LINK_STORE(g_link->gps_seq, q + 1);
      }
    }
    LINK_STORE(g_link->view_beat, GetTickCount() | 1u);
    tile();
  }
private:
  HANDLE dll;
  unsigned passed = 0;
};

void unit_start(WeatherShell *shell)
{
  g_shell = shell;
  HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(link_block), LINK_MAP);
  g_link = h ? (link_block *)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(link_block)) : 0;
  if (!g_link) { ihu_log(L"[home] no shared memory with the service, error %u", GetLastError()); return; }
  LINK_STORE(g_link->gps_state, GPS_OFF);
  HANDLE m = LoadLibraryW(L"QtVictoriaIF.dll");
  UnitPump *p = new (ihu_alloc(sizeof(UnitPump) + 64)) UnitPump(m);
  ihu_log(L"[home] looking after the unit, timer %d", p->startTimer(500, Qt::CoarseTimer));
}

void unit_stop()
{
  if (g_link) gps(0, false);
}
