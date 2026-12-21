/* Narzędzie testowe: wirtualny rysik (uinput) jak w laptopie 2 w 1 – do testów w maszynie wirtualnej
 * (scripts/test-vm.sh tablet). Wymaga dostępu do /dev/uinput (root).
 * Użycie: kafel-uinput-pen < polecenia
 * Polecenia (po jednym w wierszu; x, y – ułamek ekranu 0…1, p – nacisk 0…1, tx ty – nachylenie w stopniach):
 *   in x y            rysik nad ekranem (proximity in)
 *   move x y [p tx ty]
 *   down p            dociśnięcie
 *   up
 *   button 0|1        przycisk rysika (BTN_STYLUS)
 *   out               rysik odsunięty
 *   sleep ms
 * Po utworzeniu urządzenia wypisuje "ready" i czeka 1 s (udev, libinput). */
#include <fcntl.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define MAXXY 32767
#define MAXP 4095

static int fd;

static void emit(int type, int code, int value)
{
	struct input_event ev;
	memset(&ev, 0, sizeof ev);
	ev.type = type;
	ev.code = code;
	ev.value = value;
	if (write(fd, &ev, sizeof ev) != sizeof ev) perror("write");
}
static void syn(void) { emit(EV_SYN, SYN_REPORT, 0); }

static void abs_setup(int code, int min, int max, int res)
{
	struct uinput_abs_setup a;
	memset(&a, 0, sizeof a);
	a.code = code;
	a.absinfo.minimum = min;
	a.absinfo.maximum = max;
	a.absinfo.resolution = res;
	if (ioctl(fd, UI_ABS_SETUP, &a) < 0) perror("UI_ABS_SETUP");
}

static void pos(double x, double y)
{
	emit(EV_ABS, ABS_X, (int)(x * MAXXY));
	emit(EV_ABS, ABS_Y, (int)(y * MAXXY));
}

int main(void)
{
	fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
	if (fd < 0) { perror("/dev/uinput"); return 1; }
	ioctl(fd, UI_SET_EVBIT, EV_KEY);
	ioctl(fd, UI_SET_EVBIT, EV_ABS);
	ioctl(fd, UI_SET_KEYBIT, BTN_TOOL_PEN);
	ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH);
	ioctl(fd, UI_SET_KEYBIT, BTN_STYLUS);
	ioctl(fd, UI_SET_ABSBIT, ABS_X);
	ioctl(fd, UI_SET_ABSBIT, ABS_Y);
	ioctl(fd, UI_SET_ABSBIT, ABS_PRESSURE);
	ioctl(fd, UI_SET_ABSBIT, ABS_TILT_X);
	ioctl(fd, UI_SET_ABSBIT, ABS_TILT_Y);
	ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_DIRECT);       /* rysik na ekranie (jak w laptopie 2 w 1) */
	abs_setup(ABS_X, 0, MAXXY, 100);
	abs_setup(ABS_Y, 0, MAXXY, 160);                    /* ok. 328 × 205 mm – proporcje 16:10 */
	abs_setup(ABS_PRESSURE, 0, MAXP, 0);
	abs_setup(ABS_TILT_X, -64, 63, 57);                 /* 57 jednostek/radian = stopnie */
	abs_setup(ABS_TILT_Y, -64, 63, 57);

	struct uinput_setup us;
	memset(&us, 0, sizeof us);
	us.id.bustype = BUS_USB;
	us.id.vendor = 0x1d50;
	us.id.product = 0x6122;
	strcpy(us.name, "Kafel Test Pen");
	if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) { perror("uinput"); return 1; }
	sleep(1);
	printf("ready\n");
	fflush(stdout);

	char line[256];
	double x = 0.5, y = 0.5;
	while (fgets(line, sizeof line, stdin)) {
		char cmd[32];
		double a = 0, b = 0, c = 0, d = 0, e = 0;
		int n = sscanf(line, "%31s %lf %lf %lf %lf %lf", cmd, &a, &b, &c, &d, &e);
		if (n < 1) continue;
		if (!strcmp(cmd, "in")) {
			x = a; y = b;
			emit(EV_KEY, BTN_TOOL_PEN, 1);
			pos(x, y);
			emit(EV_ABS, ABS_PRESSURE, 0);
			syn();
		} else if (!strcmp(cmd, "move")) {
			x = a; y = b;
			pos(x, y);
			if (n >= 4) emit(EV_ABS, ABS_PRESSURE, (int)(c * MAXP));
			if (n >= 6) { emit(EV_ABS, ABS_TILT_X, (int)(d * 57 / 57.2958)); emit(EV_ABS, ABS_TILT_Y, (int)(e * 57 / 57.2958)); }
			syn();
		} else if (!strcmp(cmd, "down")) {
			emit(EV_KEY, BTN_TOUCH, 1);
			emit(EV_ABS, ABS_PRESSURE, (int)(a * MAXP));
			syn();
		} else if (!strcmp(cmd, "up")) {
			emit(EV_KEY, BTN_TOUCH, 0);
			emit(EV_ABS, ABS_PRESSURE, 0);
			syn();
		} else if (!strcmp(cmd, "button")) {
			emit(EV_KEY, BTN_STYLUS, a != 0);
			syn();
		} else if (!strcmp(cmd, "out")) {
			emit(EV_KEY, BTN_TOUCH, 0);
			emit(EV_ABS, ABS_PRESSURE, 0);
			emit(EV_KEY, BTN_TOOL_PEN, 0);
			syn();
		} else if (!strcmp(cmd, "sleep")) {
			usleep((useconds_t)(a * 1000));
		}
		usleep(20000);
	}
	sleep(1);
	ioctl(fd, UI_DEV_DESTROY);
	close(fd);
	return 0;
}
