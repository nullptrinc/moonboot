// SPDX-License-Identifier: GPL-2.0+
#include <button.h>
#include <command.h>
#include <console.h>
#include <cyclic.h>
#include <dm.h>
#include <dm/uclass.h>
#include <env.h>
#include <video.h>
#include <time.h>
#include <linux/errno.h>
#include <linux/delay.h>
#include <linux/string.h>
#include "lunar-ui/draw.h"

static struct udevice *lunar_video;
static struct lunar_canvas lunar_frame;

static int lunar_video_init(void)
{
    struct video_priv *v;
    int ret;
    /* Diagnostics go to the serial/USB console record, never over the UI. */
    env_set("stdout", "serial");
    env_set("stderr", "serial");
    ret = uclass_first_device_err(UCLASS_VIDEO, &lunar_video);
    if (ret) return ret;
    v = dev_get_uclass_priv(lunar_video);
    if (v->xsize != 1080 || v->ysize != 2400 || v->bpix != VIDEO_BPP32 ||
        v->format != VIDEO_X8R8G8B8 || v->line_length < 1080*4)
        return -EINVAL;
    lunar_frame = (struct lunar_canvas){v->fb, v->xsize, v->ysize, v->line_length/4};
    return 0;
}

static int lunar_present(void)
{
    video_damage(lunar_video, 0, 0, lunar_frame.width, lunar_frame.height);
    return video_sync(lunar_video, true);
}

struct lunar_keys {
    struct udevice *up, *down, *power;
};

static bool lunar_pressed(struct udevice *dev)
{
    return dev && button_get_state(dev) == BUTTON_ON;
}

/* Do not feed the opening chord to button-kbd as navigation or Enter. */
static void lunar_wait_release(const struct lunar_keys *keys)
{
    unsigned long start = get_timer(0), quiet = start;

    while (get_timer(start) < 3000) {
        if (lunar_pressed(keys->up) || lunar_pressed(keys->down) ||
            lunar_pressed(keys->power))
            quiet = get_timer(0);
        else if (get_timer(quiet) >= 60)
            break;
        schedule();
        udelay(5000);
    }
}

static int lunar_picker(int delay, const struct lunar_keys *keys)
{
    int selected = 0, previous = -1, previous_seconds = -2, escape = 0;
    unsigned long start = get_timer(0);
    for (;;) {
        int seconds = delay < 0 ? -1 : delay - get_timer(start)/1000;
        if (seconds < 0 && delay >= 0) seconds = 0;
        if (selected != previous || seconds != previous_seconds) {
            lunar_draw_menu(&lunar_frame, selected, seconds,
                            delay > 0 ? seconds*100/delay : -1);
            if (lunar_present()) return CMD_RET_FAILURE;
            if (keys) {
                lunar_wait_release(keys);
                keys = NULL;
                start = get_timer(0);
            }
            previous = selected;
            previous_seconds = seconds;
        }
        if (delay >= 0 && seconds == 0) break;
        schedule();
        if (tstc()) {
            int key = getchar();
            delay = -1; /* Any navigation cancels automatic selection. */
            if (escape == 2) {
                if (key == 'A' || key == 'D') selected = 0;
                if (key == 'B' || key == 'C') selected = 1;
                escape = 0;
            } else if (escape == 1 && key == '[') escape = 2;
            else if (key == 27) escape = 1;
            else if (key == '\r' || key == '\n') break;
            else if (key == '1') selected = 0;
            else if (key == '2') selected = 1;
            else if (key == 'q' || key == 'Q') return CMD_RET_SUCCESS;
            else escape = 0;
        }
        udelay(10000);
    }
    lunar_draw_splash(&lunar_frame);
    if (lunar_present()) return CMD_RET_FAILURE;
    if (run_command(selected ? "run android_ufs" : "run lunar_ufs", 0)) {
        lunar_draw_error(&lunar_frame);
        lunar_present();
        return CMD_RET_FAILURE;
    }
    return CMD_RET_SUCCESS;
}

static int lunar_fast(void)
{
    struct lunar_keys keys = {};
    unsigned long start;

    if (button_get_by_label("Volume Up", &keys.up) ||
        button_get_by_label("Volume Down", &keys.down)) {
        env_set("lunar_start", "keys-unavailable");
        return lunar_picker(10, NULL);
    }
    button_get_by_label("Power Button", &keys.power);
    start = get_timer(0);
    do {
        if (lunar_pressed(keys.up) || lunar_pressed(keys.down)) {
            env_set("lunar_start", "volume-menu");
            return lunar_picker(10, &keys);
        }
        schedule();
        udelay(5000);
    } while (get_timer(start) < 1000);

    env_set("lunar_start", "fast");
    return run_command("run lunar_ufs", 0) ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
}

static int do_lunarui(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
    if (argc < 2) return CMD_RET_USAGE;
    if (lunar_video_init()) return CMD_RET_FAILURE;
    if (!strcmp(argv[1], "fast")) return lunar_fast();
    if (!strcmp(argv[1], "menu"))
        return lunar_picker(argc > 2 ? simple_strtol(argv[2], NULL, 10) : 10, NULL);
    if (!strcmp(argv[1], "splash")) lunar_draw_splash(&lunar_frame);
    else if (!strcmp(argv[1], "error")) lunar_draw_error(&lunar_frame);
    else return CMD_RET_USAGE;
    return lunar_present() ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
}

U_BOOT_CMD(lunarui, 3, 0, do_lunarui, "Project Lunar graphical picker",
           "splash | fast | menu [seconds] | error");
