/* link.h - what the two programs of the app tell each other, in a block of shared memory.
 *
 * Only the view can ask the unit for its position and its tile: the unit knows an app by the run its view was
 * started with. The service does everything else. Numbers that belong together are guarded by a counter that is odd
 * while they are being written. */
#pragma once

#define LINK_MAP L"SensusVpnLink"
#define LINK_LOAD(p) __atomic_load_n(&(p), __ATOMIC_ACQUIRE)
#define LINK_STORE(p, v) __atomic_store_n(&(p), (v), __ATOMIC_RELEASE)

enum { GPS_OFF, GPS_ASKED, GPS_MISSING };

typedef struct {
  unsigned gps_want;                        /* service: 1 while the position is wanted */
  unsigned gps_state;                       /* view: GPS_... */
  unsigned gps_seq;                         /* view: grows with each position */
  int gps_lat, gps_lon;                     /* view: thousandths of an arcsecond, as the unit gives them */
  unsigned tile_seq;                        /* service: grows with each new text */
  char tile_text[64];                       /* service: "Garage open", UTF-8; "" for only the app's name */
  char tile_icon[40];                       /* service: tile-<this>.png */
  unsigned view_beat;                       /* view: the unit's clock, twice a second, also while something else is on the screen; that is what is to be found out */
} link_block;
