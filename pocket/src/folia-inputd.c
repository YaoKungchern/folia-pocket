/* folia-inputd: gamepad to mouse bridge for Folia on H700 handhelds (Xorg fbdev + XTest). */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <linux/input.h>
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>

/* H700 ANBERNIC-keys evdev codes as measured by the h700-port.sh controller map. */
#define PAD_A      304
#define PAD_B      305
#define PAD_Y      306
#define PAD_X      307
#define PAD_L1     308
#define PAD_R1     309
#define PAD_SELECT 310
#define PAD_START  311
#define PAD_GUIDE  312
#define PAD_L3     313
#define PAD_L2     314
#define PAD_R2     315
#define PAD_R3     316

#define AXIS_LX    2  /* ABS_Z  */
#define AXIS_LY    3  /* ABS_RX */
#define AXIS_RX    4  /* ABS_RY */
#define AXIS_RY    5  /* ABS_RZ */
#define AXIS_HATX  16
#define AXIS_HATY  17

#define DEADZONE   0.14
#define MAX_SPEED  520.0 /* px per second */
#define HAT_SPEED  280.0
#define SHORT_PRESS_MS 550

static Display *dpy = NULL;
static Window root_win;
static Window black_win = 0;
static int scr_w = 720, scr_h = 480;
static int blacked = 0;
static double cur_x = 360.0, cur_y = 240.0;
static volatile sig_atomic_t running = 1;
static const char *evdev_path = "/dev/input/event1";
static const char *quit_path = NULL;

static int amin[6] = { -4096, -4096, -4096, -4096, -1, -1 };
static int amax[6] = { 4096, 4096, 4096, 4096, 1, 1 };
static int aval[6] = { 0, 0, 0, 0, 0, 0 }; /* lx ly rx ry hatx haty */
static int hat_x = 0, hat_y = 0;

static int start_down = 0, select_down = 0, start_combo = 0;
static long long start_t = 0;
static int left_refs = 0, right_refs = 0;
static int forwarded[512]; /* key -> we sent a press */
static long long last_raise = 0;
static int vol_last_code = -1;
static long long vol_last_t = 0;

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static void on_signal(int sig) { (void)sig; running = 0; }

static int x_io_error(Display *d) { (void)d; _exit(0); return 0; }

static double axis_norm(int v, int idx) {
    double mid = (amin[idx] + amax[idx]) / 2.0;
    double half = (amax[idx] - amin[idx]) / 2.0;
    if (half <= 0) return 0.0;
    double n = (v - mid) / half;
    double a = fabs(n);
    if (a < DEADZONE) return 0.0;
    double s = (a - DEADZONE) / (1.0 - DEADZONE);
    if (s > 1.0) s = 1.0;
    double out = s * (0.35 + 0.65 * s);
    return n > 0 ? out : -out;
}

static void set_blackout(int on) {
    if (on && !blacked) {
        XSetWindowAttributes a;
        memset(&a, 0, sizeof a);
        a.override_redirect = True;
        a.background_pixel = BlackPixel(dpy, 0);
        black_win = XCreateWindow(dpy, root_win, 0, 0, scr_w, scr_h, 0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect | CWBackPixel, &a);
        XMapRaised(dpy, black_win);
        XFlush(dpy);
        blacked = 1;
        last_raise = now_ms();
    } else if (!on && blacked) {
        if (black_win) { XDestroyWindow(dpy, black_win); black_win = 0; }
        XFlush(dpy);
        blacked = 0;
    }
}

static void quit_game(void) {
    FILE *f = fopen(quit_path ? quit_path : "/tmp/folia-pad.quit", "w");
    if (f) { fputs("quit\n", f); fclose(f); }
    running = 0;
}

static void wheel(int button) {
    if (blacked) return;
    XTestFakeButtonEvent(dpy, button, True, 0);
    XTestFakeButtonEvent(dpy, button, False, 0);
    XFlush(dpy);
}

static void mouse_button(int button, int* refs, int down) {
    if (blacked) return;
    if (down) {
        if (*refs == 0) { XTestFakeButtonEvent(dpy, button, True, 0); XFlush(dpy); }
        (*refs)++;
    } else if (*refs > 0) {
        (*refs)--;
        if (*refs == 0) { XTestFakeButtonEvent(dpy, button, False, 0); XFlush(dpy); }
    }
}

/* 音量键：PipeWire/PulseAudio 的默认 sink 是当前实际发声的音量旋钮；
 * 没有 pactl 或脉冲服务时退回 ALSA 混音器（与 muOS 前端一致）。 */
static void adjust_volume(int code) {
    long long now = now_ms();
    if (code == vol_last_code && now - vol_last_t < 120) return; /* 两个输入设备都报同一键时去重 */
    vol_last_code = code; vol_last_t = now;
    const char *cmd;
    if (code == KEY_VOLUMEUP)
        cmd = "pactl set-sink-volume @DEFAULT_SINK@ +5% 2>/dev/null || amixer -c 0 sset 'digital volume' 4+ >/dev/null 2>&1";
    else if (code == KEY_VOLUMEDOWN)
        cmd = "pactl set-sink-volume @DEFAULT_SINK@ -5% 2>/dev/null || amixer -c 0 sset 'digital volume' 4- >/dev/null 2>&1";
    else if (code == KEY_MUTE)
        cmd = "pactl set-sink-mute @DEFAULT_SINK@ toggle 2>/dev/null || amixer -c 0 sset 'SPK' toggle >/dev/null 2>&1";
    else return;
    fprintf(stderr, "[inputd] volume key %d\n", code);
    pid_t p = fork();
    if (p == 0) {
        setsid();
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }
}

static void handle_key(int code, int value) {
    long long now = now_ms();
    if (value == 2) return; /* auto repeat */
    if (code == PAD_START) {
        if (value == 1) {
            start_down = 1; start_t = now; start_combo = 0;
            if (select_down) { start_combo = 1; quit_game(); }
        } else if (start_down) {
            start_down = 0;
            if (!start_combo && running && (now - start_t) < SHORT_PRESS_MS) set_blackout(!blacked);
        }
        return;
    }
    if (code == PAD_SELECT) {
        if (value == 1) {
            select_down = 1;
            if (start_down && !start_combo) { start_combo = 1; quit_game(); }
        } else {
            select_down = 0;
        }
        return;
    }
    if (code > 511) return;
    if (value == 1) {
        if (blacked) { forwarded[code] = 0; return; }
        forwarded[code] = 1;
        switch (code) {
            case PAD_A: case PAD_L1: case PAD_L3: case PAD_R1: case PAD_R3:
                mouse_button(1, &left_refs, 1); break;
            case PAD_B: case PAD_L2: case PAD_R2:
                mouse_button(3, &right_refs, 1); break;
            case PAD_Y: wheel(5); break;
            case PAD_X: wheel(4); break;
            default: break;
        }
    } else if (value == 0) {
        if (!forwarded[code]) return;
        forwarded[code] = 0;
        switch (code) {
            case PAD_A: case PAD_L1: case PAD_L3: case PAD_R1: case PAD_R3:
                mouse_button(1, &left_refs, 0); break;
            case PAD_B: case PAD_L2: case PAD_R2:
                mouse_button(3, &right_refs, 0); break;
            default: break;
        }
    }
}

static void handle_abs(int code, int value) {
    switch (code) {
        case AXIS_LX: aval[0] = value; break;
        case AXIS_LY: aval[1] = value; break;
        case AXIS_RX: aval[2] = value; break;
        case AXIS_RY: aval[3] = value; break;
        case AXIS_HATX: hat_x = value; aval[4] = value; break;
        case AXIS_HATY: hat_y = value; aval[5] = value; break;
        default: break;
    }
}

int main(int argc, char **argv) {
    int i;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--evdev") && i + 1 < argc) evdev_path = argv[++i];
        else if (!strcmp(argv[i], "--quit-file") && i + 1 < argc) quit_path = argv[++i];
        else if (!strcmp(argv[i], "--display") && i + 1 < argc) setenv("DISPLAY", argv[++i], 1);
    }
    signal(SIGTERM, on_signal); signal(SIGINT, on_signal); signal(SIGHUP, on_signal);
    signal(SIGCHLD, SIG_IGN);
    int fd = open(evdev_path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) { perror("[inputd] open evdev"); return 1; }
    /* 音量键/静音键可能在其它输入设备上（H700: ANBERNIC-keys=event1 已含 114/115，
     * dierct-keys-polled=event2、axp2202-pek=event0 也可能报）；都打开一起监听。 */
    int vfds[3]; int nv = 1; vfds[0] = fd;
    { const char *extra[2] = { "/dev/input/event0", "/dev/input/event2" }; int xi;
      for (xi = 0; xi < 2; xi++) { int xf = open(extra[xi], O_RDONLY | O_NONBLOCK); if (xf >= 0 && nv < 3) vfds[nv++] = xf; } }
    int axis_codes[4] = { AXIS_LX, AXIS_LY, AXIS_RX, AXIS_RY };
    for (i = 0; i < 4; i++) {
        struct input_absinfo ai;
        if (ioctl(fd, EVIOCGABS(axis_codes[i]), &ai) == 0) { amin[i] = ai.minimum; amax[i] = ai.maximum; aval[i] = ai.value; }
    }
    dpy = XOpenDisplay(NULL);
    if (!dpy) { fprintf(stderr, "[inputd] cannot open X display\n"); return 1; }
    XSetIOErrorHandler(x_io_error);
    int screen = DefaultScreen(dpy);
    root_win = RootWindow(dpy, screen);
    scr_w = DisplayWidth(dpy, screen); scr_h = DisplayHeight(dpy, screen);
    {
        Window r1, c1; int rx, ry, wx, wy; unsigned int mask;
        if (XQueryPointer(dpy, root_win, &r1, &c1, &rx, &ry, &wx, &wy, &mask)) { cur_x = rx; cur_y = ry; }
    }
    long long last = now_ms();
    while (running) {
        struct pollfd pfds[3]; int j;
        for (j = 0; j < nv; j++) { pfds[j].fd = vfds[j]; pfds[j].events = POLLIN; pfds[j].revents = 0; }
        int pr = poll(pfds, nv, 8);
        if (pr > 0) {
            for (j = 0; j < nv; j++) {
                if (!(pfds[j].revents & POLLIN)) continue;
                struct input_event evs[64];
                ssize_t n = read(pfds[j].fd, evs, sizeof evs);
                ssize_t k;
                for (k = 0; n > 0 && k < n / (ssize_t)sizeof(struct input_event); k++) {
                    if (evs[k].type == EV_KEY && (evs[k].code == KEY_VOLUMEUP || evs[k].code == KEY_VOLUMEDOWN || evs[k].code == KEY_MUTE)) {
                        if (evs[k].value == 1) adjust_volume(evs[k].code);
                        continue;
                    }
                    if (j != 0) continue; /* 只有手柄设备驱动鼠标/滚轮/按键映射 */
                    if (evs[k].type == EV_ABS) handle_abs(evs[k].code, evs[k].value);
                    else if (evs[k].type == EV_KEY) handle_key(evs[k].code, evs[k].value);
                }
            }
        } else if (pr < 0 && errno != EINTR) {
            break;
        }
        long long now = now_ms();
        double dt = (now - last) / 1000.0; last = now;
        if (dt > 0.1) dt = 0.1; if (dt < 0) dt = 0;
        if (!blacked) {
            double vx = 0.0, vy = 0.0;
            vx += axis_norm(aval[0], 0) * MAX_SPEED;
            vy += axis_norm(aval[1], 1) * MAX_SPEED;
            vx += axis_norm(aval[2], 2) * MAX_SPEED;
            vy += axis_norm(aval[3], 3) * MAX_SPEED;
            vx += hat_x * HAT_SPEED;
            vy += hat_y * HAT_SPEED;
            if (vx != 0.0 || vy != 0.0) {
                cur_x += vx * dt; cur_y += vy * dt;
                if (cur_x < 0) cur_x = 0; if (cur_x > scr_w - 1) cur_x = scr_w - 1;
                if (cur_y < 0) cur_y = 0; if (cur_y > scr_h - 1) cur_y = scr_h - 1;
                XTestFakeMotionEvent(dpy, -1, (int)(cur_x + 0.5), (int)(cur_y + 0.5), 0);
                XFlush(dpy);
            }
        } else if (now - last_raise > 800) {
            XRaiseWindow(dpy, black_win); XFlush(dpy); last_raise = now;
        }
    }
    if (black_win) { XDestroyWindow(dpy, black_win); XFlush(dpy); }
    XCloseDisplay(dpy);
    close(fd);
    return 0;
}