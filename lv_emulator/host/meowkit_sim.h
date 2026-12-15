#ifndef MEOWKIT_SIM_H
#define MEOWKIT_SIM_H

#include <stdint.h>

#define SIM_WIDTH 320
#define SIM_HEIGHT 240

enum SimKey { SIM_UP, SIM_RIGHT, SIM_DOWN, SIM_LEFT, SIM_A, SIM_B };
enum SimRoute { SIM_HOME, SIM_APPS, SIM_CLOCK, SIM_SETTINGS, SIM_SD, SIM_DETAILS };

/* One simulator per process. Call sim_step() on the same thread as input. */
void sim_init(void);
void sim_step(int milliseconds);
void sim_pointer(int x, int y, int pressed);
void sim_nav(int key);
void sim_route(int route);
const char *sim_state_json(void);
void sim_set_battery(int percent, int charging);
void sim_set_sd(int inserted);
void sim_set_wifi(int enabled);

/* Frontend callbacks. The framebuffer is a packed RGBA8888 screen. */
void sim_host_present(const uint8_t *rgba);
void sim_host_notice(const char *message);
void sim_host_reset(void);

#endif
