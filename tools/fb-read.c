/* Narzędzie testowe (root): co karta naprawdę wyświetla – bufor każdego włączonego CRTC i piksel w podanym miejscu.
 * Użycie: kafel-fb-read /dev/dri/cardN X Y
 * Wyjście: „crtc=ID fb=ID SZERxWYS format=XR24 piksel=rrggbb”. */
#include <drm_fourcc.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	int fd = open(argv[1], O_RDWR | O_CLOEXEC);
	if (fd < 0) { perror(argv[1]); return 1; }
	drmDropMaster(fd);
	const int x = atoi(argv[2]), y = atoi(argv[3]);
	drmModeResPtr res = drmModeGetResources(fd);
	for (int i = 0; res && i < res->count_crtcs; ++i) {
		drmModeCrtcPtr crtc = drmModeGetCrtc(fd, res->crtcs[i]);
		if (!crtc || !crtc->buffer_id) continue;
		drmModeFB2Ptr fb = drmModeGetFB2(fd, crtc->buffer_id);
		if (!fb) { perror("GetFB2"); continue; }
		int prime = -1;
		unsigned pixel = 0;
		const char *note = "";
		if (fb->handles[0] && !drmPrimeHandleToFD(fd, fb->handles[0], O_CLOEXEC | O_RDWR, &prime)) {
			size_t len = fb->offsets[0] + (size_t)fb->pitches[0] * fb->height;
			if (x >= (int)fb->width || y >= (int)fb->height) { printf("crtc=%u fb=%u %ux%u format=%.4s\n", crtc->crtc_id, fb->fb_id, fb->width, fb->height, (char *)&fb->pixel_format); continue; }
			unsigned char *p = mmap(NULL, len, PROT_READ, MAP_SHARED, prime, 0);
			if (p == MAP_FAILED) note = " (bez odczytu)";
			else pixel = fb->pixel_format == DRM_FORMAT_NV12
				? p[fb->offsets[0] + (size_t)y * fb->pitches[0] + x]        /* sama jasność */
				: *(unsigned *)(p + fb->offsets[0] + (size_t)y * fb->pitches[0] + x * 4) & 0xffffff;
		} else note = " (bez uchwytu)";
		printf("crtc=%u fb=%u %ux%u format=%.4s piksel=%06x%s\n", crtc->crtc_id, fb->fb_id, fb->width, fb->height,
		       (char *)&fb->pixel_format, pixel, note);
	}
	return 0;
}
