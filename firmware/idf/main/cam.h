#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool deskbot_cam_init(const char *pins);
void *cam_task_handle(void);   /* presence task handle (stack watermark telemetry) */
bool cam_ok(void);
bool cam_photo(uint8_t **jpg, size_t *len);

typedef struct {
  bool moving;
  float x, y;
  bool away;
  bool arrived;
  bool ok;
  int diff;
  uint32_t frames;
  int mode;
  bool sleeping;
} deskbot_presence_t;

void cam_start_presence(bool mirror);
void cam_pause_presence(bool paused);
void cam_set_flip(bool vflip, bool hmirror);
void cam_get_flip(bool *vflip, bool *hmirror);
void cam_set_mode(int mode);
int cam_get_mode(void);
deskbot_presence_t cam_presence(void);
/* One-shot: only the UI loop consumes "somebody arrived". Reading the status
   from the web server used to clear it first, so a greeting could be lost. */
bool cam_take_arrival(void);
void cam_sensor_standby(void);

#ifdef __cplusplus
}
#endif
