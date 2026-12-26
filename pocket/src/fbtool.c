#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/fb.h>

static void show(struct fb_var_screeninfo *v){
    printf("xres=%u yres=%u xres_v=%u yres_v=%u bpp=%u nonstd=%u\n", v->xres, v->yres, v->xres_virtual, v->yres_virtual, v->bits_per_pixel, v->nonstd);
    printf("r=%u/%u g=%u/%u b=%u/%u a=%u/%u\n", v->red.offset, v->red.length, v->green.offset, v->green.length, v->blue.offset, v->blue.length, v->transp.offset, v->transp.length);
    printf("activate=%u vm=%u sync=%u xoffset=%u yoffset=%u\n", v->activate, v->vmode, v->sync, v->xoffset, v->yoffset);
}

int main(int argc, char **argv){
    if (argc < 2) { fprintf(stderr, "usage: fbtool show|save|restore [file]\n"); return 1; }
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) { perror("open /dev/fb0"); return 1; }
    struct fb_var_screeninfo vi;
    memset(&vi, 0, sizeof vi);
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vi)) { perror("FBIOGET_VSCREENINFO"); close(fd); return 1; }
    if (!strcmp(argv[1], "show")) { show(&vi); close(fd); return 0; }
    if (!strcmp(argv[1], "save")) {
        if (argc < 3) { fprintf(stderr, "save needs file\n"); close(fd); return 1; }
        FILE *f = fopen(argv[2], "wb"); if (!f) { perror("fopen"); close(fd); return 1; }
        fwrite(&vi, 1, sizeof vi, f); fclose(f); show(&vi); close(fd); return 0;
    }
    if (!strcmp(argv[1], "restore")) {
        if (argc < 3) { fprintf(stderr, "restore needs file\n"); close(fd); return 1; }
        FILE *f = fopen(argv[2], "rb"); if (!f) { perror("fopen"); close(fd); return 1; }
        struct fb_var_screeninfo sv; memset(&sv, 0, sizeof sv);
        if (fread(&sv, 1, sizeof sv, f) != sizeof sv) { fprintf(stderr, "short read\n"); fclose(f); close(fd); return 1; }
        fclose(f);
        if (ioctl(fd, FBIOPUT_VSCREENINFO, &sv)) { perror("FBIOPUT_VSCREENINFO"); close(fd); return 1; }
        printf("restored\n"); show(&sv); close(fd); return 0;
    }
    fprintf(stderr, "unknown cmd\n"); close(fd); return 1;
}