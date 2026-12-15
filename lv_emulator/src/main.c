/* SDL2 desktop frontend for the shared, hardware-free MeowKit LVGL host. */
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "meowkit_sim.h"

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static uint8_t frame[SIM_WIDTH * SIM_HEIGHT * 4];
static unsigned frame_count;
static bool frame_dirty, quit_requested, sd_inserted = true;
static int pointer_x, pointer_y;
enum PointerOwner { POINTER_NONE, POINTER_MOUSE, POINTER_TOUCH };
static enum PointerOwner pointer_owner;
static SDL_TouchID active_touch;
static SDL_FingerID active_finger;
static const char window_title[] = "MeowKit-S3 LVGL Emulator";

void sim_host_present(const uint8_t *rgba)
{
    if (!rgba) return;
    memcpy(frame, rgba, sizeof(frame));
    ++frame_count;
    frame_dirty = true;
}

void sim_host_notice(const char *message)
{
    if (!message) return;
    fprintf(stderr, "[MeowKit-S3] %s\n", message);
}

void sim_host_reset(void)
{
    sim_host_notice("Simulated restart requested. Start the emulator again to reboot its UI.");
    quit_requested = true;
}

static int clamp(int value, int maximum)
{
    return value < 0 ? 0 : value >= maximum ? maximum - 1 : value;
}

static bool inside_display(int x, int y)
{
    return x >= 0 && x < SIM_WIDTH && y >= 0 && y < SIM_HEIGHT;
}

static void pointer_update(int x, int y, bool pressed)
{
    pointer_x = clamp(x, SIM_WIDTH);
    pointer_y = clamp(y, SIM_HEIGHT);
    sim_pointer(pointer_x, pointer_y, pressed ? 1 : 0);
}

static void pointer_release(void)
{
    if (pointer_owner != POINTER_NONE) {
        pointer_update(pointer_x, pointer_y, false);
        if (pointer_owner == POINTER_MOUSE) SDL_CaptureMouse(SDL_FALSE);
        pointer_owner = POINTER_NONE;
    }
}

static void key_pressed(SDL_Keycode key, SDL_Keymod modifiers)
{
    int nav = -1;
    if (key == SDLK_q && (modifiers & KMOD_CTRL)) {
        quit_requested = true;
        return;
    }
    switch (key) {
        case SDLK_UP: nav = 0; break;
        case SDLK_RIGHT: nav = 1; break;
        case SDLK_DOWN: nav = 2; break;
        case SDLK_LEFT: nav = 3; break;
        case SDLK_a: case SDLK_RETURN: case SDLK_KP_ENTER: nav = 4; break;
        case SDLK_b: case SDLK_ESCAPE: nav = 5; break;
        default: break;
    }
    if (nav >= 0) {
        pointer_release();
        sim_nav(nav);
    } else if (key >= SDLK_F1 && key <= SDLK_F6) {
        pointer_release();
        sim_route((int)(key - SDLK_F1));
    } else if (key == SDLK_F7) {
        sd_inserted = !sd_inserted;
        sim_set_sd(sd_inserted ? 1 : 0);
        sim_host_notice(sd_inserted ? "Simulated SD card inserted." : "Simulated SD card removed.");
    }
}

static void handle_event(const SDL_Event *event)
{
    switch (event->type) {
        case SDL_QUIT:
            quit_requested = true;
            break;
        case SDL_KEYDOWN:
            if (!event->key.repeat)
                key_pressed(event->key.keysym.sym, (SDL_Keymod)event->key.keysym.mod);
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (event->button.which == SDL_TOUCH_MOUSEID || event->button.button != SDL_BUTTON_LEFT ||
                pointer_owner != POINTER_NONE || !inside_display(event->button.x, event->button.y)) break;
            pointer_owner = POINTER_MOUSE;
            SDL_CaptureMouse(SDL_TRUE);
            pointer_update(event->button.x, event->button.y, true);
            break;
        case SDL_MOUSEMOTION:
            if (event->motion.which != SDL_TOUCH_MOUSEID && pointer_owner == POINTER_MOUSE)
                pointer_update(event->motion.x, event->motion.y, true);
            break;
        case SDL_MOUSEBUTTONUP:
            if (event->button.which != SDL_TOUCH_MOUSEID && event->button.button == SDL_BUTTON_LEFT &&
                pointer_owner == POINTER_MOUSE) {
                pointer_update(event->button.x, event->button.y, false);
                pointer_release();
            }
            break;
        case SDL_FINGERDOWN:
        case SDL_FINGERMOTION:
        case SDL_FINGERUP: {
            /* SDL logical sizing also normalizes touch to the logical display.
             * Ignore SDL's mouse synthesis and track one real finger only. */
            const SDL_TouchFingerEvent *finger = &event->tfinger;
            if (finger->touchId == SDL_MOUSE_TOUCHID) break;
            int x = (int)(finger->x * SIM_WIDTH), y = (int)(finger->y * SIM_HEIGHT);
            if (event->type == SDL_FINGERDOWN) {
                if (pointer_owner != POINTER_NONE || !inside_display(x, y)) break;
                pointer_owner = POINTER_TOUCH;
                active_touch = finger->touchId;
                active_finger = finger->fingerId;
            }
            if (pointer_owner != POINTER_TOUCH || finger->touchId != active_touch ||
                finger->fingerId != active_finger) break;
            pointer_update(x, y, event->type != SDL_FINGERUP);
            if (event->type == SDL_FINGERUP) pointer_release();
            break;
        }
        case SDL_WINDOWEVENT:
            if (event->window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
                event->window.event == SDL_WINDOWEVENT_LEAVE) pointer_release();
            if (event->window.event == SDL_WINDOWEVENT_EXPOSED ||
                event->window.event == SDL_WINDOWEVENT_SIZE_CHANGED) frame_dirty = true;
            if (event->window.event == SDL_WINDOWEVENT_CLOSE) quit_requested = true;
            break;
        default: break;
    }
}

static void process_events(void)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) handle_event(&event);
}

/* The texture is RGBA bytes, independent of the platform's integer endian. */
static bool draw_frame(void)
{
    if (SDL_UpdateTexture(texture, NULL, frame, SIM_WIDTH * 4) < 0) return false;
    if (SDL_SetRenderDrawColor(renderer, 14, 16, 20, 255) < 0 || SDL_RenderClear(renderer) < 0) return false;
    if (SDL_RenderCopy(renderer, texture, NULL, NULL) < 0) return false;
    frame_dirty = false;
    return true;
}

static void advance(int milliseconds)
{
    while (milliseconds > 0) {
        int step = milliseconds < 20 ? milliseconds : 20;
        sim_step(step);
        milliseconds -= step;
    }
}

static bool expect_screen(const char *name)
{
    char expected[64];
    const char *state = sim_state_json();
    snprintf(expected, sizeof(expected), "\"screen\":\"%s\"", name);
    if (state && strstr(state, expected)) return true;
    fprintf(stderr, "SMOKE FAIL: expected screen %s; state=%s\n", name, state ? state : "(null)");
    return false;
}

static bool smoke_key(SDL_Keycode key, const char *screen)
{
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_KEYDOWN;
    event.key.windowID = SDL_GetWindowID(window);
    event.key.state = SDL_PRESSED;
    event.key.keysym.sym = key;
    if (SDL_PushEvent(&event) != 1) return false;
    process_events();
    advance(700);
    return expect_screen(screen);
}

static void smoke_mouse(int x, int y, bool pressed)
{
    SDL_Event event;
    SDL_zero(event);
    event.type = pressed ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    event.button.windowID = SDL_GetWindowID(window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = x;
    event.button.y = y;
    /* These coordinates represent events after SDL's logical-size filter. */
    handle_event(&event);
    advance(pressed ? 80 : 700);
}

static int smoke_test(void)
{
    static uint8_t readback[SIM_WIDTH * SIM_HEIGHT * 4];
    advance(100);
    if (!frame_count || !expect_screen("home")) return 1;
    bool nonuniform = false;
    for (size_t i = 0; i < sizeof(frame); i += 4) {
        if (frame[i + 3] != 255) {
            fprintf(stderr, "SMOKE FAIL: framebuffer contains transparent pixels.\n");
            return 1;
        }
        if (memcmp(frame, frame + i, 3)) nonuniform = true;
    }
    if (!nonuniform || !draw_frame() ||
        SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_RGBA32, readback, SIM_WIDTH * 4) < 0 ||
        memcmp(readback, frame, sizeof(frame))) {
        fprintf(stderr, "SMOKE FAIL: SDL renderer did not reproduce the LVGL RGBA frame: %s\n", SDL_GetError());
        return 1;
    }
    SDL_RenderPresent(renderer);
    puts("PASS native LVGL frame, RGBA texture upload, and SDL renderer readback");

    const SDL_Keycode keys[] = {SDLK_LEFT, SDLK_RIGHT, SDLK_RIGHT, SDLK_LEFT, SDLK_UP, SDLK_DOWN, SDLK_DOWN, SDLK_UP};
    const char *screens[] = {"apps", "home", "settings", "home", "clock", "home", "sd", "home"};
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i)
        if (!smoke_key(keys[i], screens[i])) return 1;
    puts("PASS SDL keyboard events and all four hub navigation directions");

    const char *routes[] = {"home", "apps", "clock", "settings", "sd", "details"};
    for (int i = 0; i < 6; ++i)
        if (!smoke_key(SDLK_F1 + i, routes[i])) return 1;
    if (!smoke_key(SDLK_b, "settings") || !smoke_key(SDLK_F6, "details") ||
        !smoke_key(SDLK_a, "home") || !smoke_key(SDLK_F6, "details") ||
        !smoke_key(SDLK_ESCAPE, "settings") || !smoke_key(SDLK_F6, "details") ||
        !smoke_key(SDLK_RETURN, "home")) return 1;
    puts("PASS F1-F6 routes, A/B, and Enter/Escape aliases");

    if (!smoke_key(SDLK_F4, "settings")) return 1;
    bool ble_before = strstr(sim_state_json(), "\"ble\":true") != NULL;
    smoke_mouse(193, 170, true);
    smoke_mouse(193, 170, false);
    bool ble_after = strstr(sim_state_json(), "\"ble\":true") != NULL;
    if (ble_before == ble_after || pointer_owner != POINTER_NONE) {
        fputs("SMOKE FAIL: SDL pointer tap did not toggle the native BLE setting.\n", stderr);
        return 1;
    }
    SDL_Event touch;
    SDL_zero(touch);
    touch.type = SDL_FINGERDOWN;
    touch.tfinger.touchId = 1;
    touch.tfinger.fingerId = 1;
    touch.tfinger.x = 193.0f / SIM_WIDTH;
    touch.tfinger.y = 170.0f / SIM_HEIGHT;
    handle_event(&touch);
    advance(80);
    SDL_Event synthesized;
    SDL_zero(synthesized);
    synthesized.type = SDL_MOUSEBUTTONUP;
    synthesized.button.which = SDL_TOUCH_MOUSEID;
    synthesized.button.button = SDL_BUTTON_LEFT;
    handle_event(&synthesized);
    touch.type = SDL_FINGERUP;
    touch.tfinger.fingerId = 2;
    handle_event(&touch);
    if (pointer_owner != POINTER_TOUCH) {
        fputs("SMOKE FAIL: synthetic mouse or second finger interrupted the active touch.\n", stderr);
        return 1;
    }
    touch.tfinger.fingerId = 1;
    handle_event(&touch);
    advance(700);
    if ((strstr(sim_state_json(), "\"ble\":true") != NULL) != ble_before || pointer_owner != POINTER_NONE) {
        fputs("SMOKE FAIL: SDL finger tap did not toggle the native BLE setting.\n", stderr);
        return 1;
    }
    puts("PASS single-finger input and synthesized mouse/multitouch deduplication");
    /* Focus loss must never leave LVGL with a stuck pointer. */
    smoke_mouse(10, 10, true);
    SDL_Event focus;
    SDL_zero(focus);
    focus.type = SDL_WINDOWEVENT;
    focus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    handle_event(&focus);
    advance(100);
    if (pointer_owner != POINTER_NONE) return 1;
    puts("PASS native touch control through mouse events and focus-loss release");

    if (!smoke_key(SDLK_F5, "sd") || !smoke_key(SDLK_F7, "sd")) return 1;
    if (!strstr(sim_state_json(), "\"sd\":0") || !smoke_key(SDLK_F7, "sd") ||
        !strstr(sim_state_json(), "\"sd\":1")) {
        fputs("SMOKE FAIL: SD hot removal/insertion state.\n", stderr);
        return 1;
    }
    puts("PASS simulated SD hot removal and insertion");
    if (strcmp(SDL_GetWindowTitle(window), window_title) != 0) {
        fputs("SMOKE FAIL: window title changed after a notice.\n", stderr);
        return 1;
    }
    puts("PASS fixed window title after simulator notices");

    SDL_SetWindowSize(window, 800, 480);
    SDL_PumpEvents();
    float center_x, center_y, edge_x, edge_y;
    SDL_RenderWindowToLogical(renderer, 400, 240, &center_x, &center_y);
    SDL_RenderWindowToLogical(renderer, 0, 240, &edge_x, &edge_y);
    if (center_x < 159 || center_x > 161 || center_y < 119 || center_y > 121 || edge_x >= 0) {
        fprintf(stderr, "SMOKE FAIL: resized letterbox input mapping: center=(%g,%g), edge=(%g,%g)\n",
                center_x, center_y, edge_x, edge_y);
        return 1;
    }
    puts("PASS resizable 4:3 letterbox and logical input coordinate mapping");
    printf("SMOKE PASS: %u rendered LVGL frames; %s\n", frame_count, sim_state_json());
    return 0;
}

static void usage(const char *program)
{
    printf("Usage: %s [--scale 1..6] [--smoke]\n"
           "  Mouse/touch: tap and drag the native 320x240 LVGL display.\n"
           "  Arrow keys: direction; A/Enter: A; B/Escape: B.\n"
           "  F1 home, F2 apps, F3 clock, F4 settings, F5 SD, F6 details.\n"
           "  F7 toggles the simulated SD card; Ctrl+Q or close exits.\n"
           "  --scale sets the initial window size (default: 2x).\n"
           "  --smoke uses SDL's dummy video driver and a hidden software renderer.\n", program);
}

int main(int argc, char **argv)
{
    bool smoke = false;
    int scale = 2, result = 1;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--smoke")) smoke = true;
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { usage(argv[0]); return 0; }
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) {
            char *end;
            long parsed = strtol(argv[++i], &end, 10);
            if (!argv[i][0] || *end || parsed < 1 || parsed > 6) { usage(argv[0]); return 2; }
            scale = (int)parsed;
        } else { usage(argv[0]); return 2; }
    }
    SDL_SetMainReady();
    if (smoke && SDL_setenv("SDL_VIDEODRIVER", "dummy", 1) < 0) return 1;
#ifdef _WIN32
    /* Use physical pixels for the display area, including on high-DPI monitors. */
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
    SDL_SetHint("SDL_WINDOWS_DPI_SCALING", "0");
#endif
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) < 0) goto cleanup;
    window = SDL_CreateWindow(window_title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SIM_WIDTH * (smoke ? 1 : scale), SIM_HEIGHT * (smoke ? 1 : scale),
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (smoke ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN));
    if (!window) goto cleanup;
    SDL_SetWindowMinimumSize(window, SIM_WIDTH, SIM_HEIGHT);
    if (!smoke) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer || SDL_RenderSetLogicalSize(renderer, SIM_WIDTH, SIM_HEIGHT) < 0) goto cleanup;
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, SIM_WIDTH, SIM_HEIGHT);
    if (!texture || SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE) < 0) goto cleanup;
    sim_init();
    if (smoke) { result = smoke_test(); goto cleanup; }
    usage(argv[0]);
    Uint32 previous = SDL_GetTicks();
    while (!quit_requested) {
        process_events();
        if (quit_requested) break;
        Uint32 now = SDL_GetTicks(), elapsed = now - previous;
        if (elapsed) {
            previous = now;
            sim_step(elapsed > 100 ? 100 : (int)elapsed);
        }
        if (frame_dirty) {
            if (!draw_frame()) goto cleanup;
            SDL_RenderPresent(renderer);
        }
        SDL_Delay(5);
    }
    pointer_release();
    result = 0;
cleanup:
    if (result && SDL_GetError()[0]) fprintf(stderr, "SDL: %s\n", SDL_GetError());
    if (texture) SDL_DestroyTexture(texture);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
