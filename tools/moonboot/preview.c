/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../cmd/lunar-ui/draw.h"
int main(int argc, char **argv)
{
    struct lunar_canvas c = {calloc(1080*2400, 4), 1080, 2400, 1080};
    if (!c.pixels) return 1;
    if (argc > 1 && !strcmp(argv[1], "splash")) lunar_draw_splash(&c);
    else lunar_draw_menu(&c, argc > 1 ? atoi(argv[1]) : 0, 10, 100);
    printf("P6\n1080 2400\n255\n");
    for (int i = 0; i < 1080*2400; i++) {
        unsigned pixel = c.pixels[i];
        putchar(pixel>>16); putchar(pixel>>8); putchar(pixel);
    }
    free(c.pixels);
    return ferror(stdout) != 0;
}
