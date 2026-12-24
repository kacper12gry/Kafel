/* Narzędzie testowe: wirtualna mysz, gładzik i klawiatura (uinput) – scripts/test-vm.sh input. Wymaga /dev/uinput (root).
 * Użycie: kafel-uinput-input mouse|touchpad|keyboard|touchscreen < polecenia (po jednym w wierszu):
 *   rel dx dy | wheel ząbki | button left|right 0|1     mysz (button także gładzik)
 *   tap                                                 gładzik: krótkie dotknięcie jednym palcem
 *   scroll mm                                           gładzik: dwa palce w dół o tyle milimetrów
 *   pinch ile | swipe3 mm                              gładzik: dwa palce rozsuwane (ile > 1) albo zsuwane; trzy palce w prawo
 *   key kod 0|1                                         klawiatura
 *   down slot x y | up slot                             ekran dotykowy: palec, położenie w promilach ekranu
 *   sleep ms
 * Po utworzeniu urządzenia czeka 1 s (udev, libinput). */
#include <fcntl.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define RES 40              /* jednostek na mm */
#define PADW (100 * RES)
#define PADH (70 * RES)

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

static void abs_setup(int code, int max, int res)
{
	struct uinput_abs_setup a;
	memset(&a, 0, sizeof a);
	a.code = code;
	a.absinfo.maximum = max;
	a.absinfo.resolution = res;
	ioctl(fd, UI_SET_ABSBIT, code);
	ioctl(fd, UI_ABS_SETUP, &a);
}

static void finger(int slot, int id, int x, int y)
{
	emit(EV_ABS, ABS_MT_SLOT, slot);
	emit(EV_ABS, ABS_MT_TRACKING_ID, id);
	if (id < 0) return;
	emit(EV_ABS, ABS_MT_POSITION_X, x);
	emit(EV_ABS, ABS_MT_POSITION_Y, y);
	if (slot == 0) { emit(EV_ABS, ABS_X, x); emit(EV_ABS, ABS_Y, y); }
}

int main(int argc, char **argv)
{
	const char *kind = argc > 1 ? argv[1] : "mouse";
	const int pad = !strcmp(kind, "touchpad"), kbd = !strcmp(kind, "keyboard"), ts = !strcmp(kind, "touchscreen");
	fd = open("/dev/uinput", O_WRONLY);
	if (fd < 0) { perror("/dev/uinput"); return 1; }
	ioctl(fd, UI_SET_EVBIT, EV_KEY);
	if (kbd) {
		for (int k = 1; k < 128; ++k) ioctl(fd, UI_SET_KEYBIT, k);
	} else if (!ts) {
		ioctl(fd, UI_SET_KEYBIT, BTN_LEFT);
		ioctl(fd, UI_SET_KEYBIT, BTN_RIGHT);
	}
	if (pad || ts) {
		ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH);
		if (pad) {
			ioctl(fd, UI_SET_KEYBIT, BTN_TOOL_FINGER);
			ioctl(fd, UI_SET_KEYBIT, BTN_TOOL_DOUBLETAP);
			ioctl(fd, UI_SET_KEYBIT, BTN_TOOL_TRIPLETAP);
		}
		ioctl(fd, UI_SET_PROPBIT, pad ? INPUT_PROP_POINTER : INPUT_PROP_DIRECT);
		ioctl(fd, UI_SET_EVBIT, EV_ABS);
		abs_setup(ABS_X, PADW, RES);
		abs_setup(ABS_Y, PADH, RES);
		abs_setup(ABS_MT_SLOT, 4, 0);
		abs_setup(ABS_MT_TRACKING_ID, 65535, 0);
		abs_setup(ABS_MT_POSITION_X, PADW, RES);
		abs_setup(ABS_MT_POSITION_Y, PADH, RES);
	} else if (!kbd) {
		ioctl(fd, UI_SET_EVBIT, EV_REL);
		ioctl(fd, UI_SET_RELBIT, REL_X);
		ioctl(fd, UI_SET_RELBIT, REL_Y);
		ioctl(fd, UI_SET_RELBIT, REL_WHEEL);
		ioctl(fd, UI_SET_RELBIT, REL_WHEEL_HI_RES);
	}
	struct uinput_setup us;
	memset(&us, 0, sizeof us);
	us.id.bustype = BUS_USB;
	us.id.vendor = 0x1209;
	us.id.product = pad ? 2 : kbd ? 3 : ts ? 4 : 1;
	snprintf(us.name, sizeof us.name, "Kafel test %s", kind);
	if (ioctl(fd, UI_DEV_SETUP, &us) || ioctl(fd, UI_DEV_CREATE)) { perror("uinput"); return 1; }
	sleep(1);

	char line[128], b[16];
	int x, y, slot, fingers = 0, id = 1;
	float mm;
	while (fgets(line, sizeof line, stdin)) {
		if (sscanf(line, "rel %d %d", &x, &y) == 2) { emit(EV_REL, REL_X, x); emit(EV_REL, REL_Y, y); syn(); }
		else if (sscanf(line, "wheel %d", &x) == 1) { emit(EV_REL, REL_WHEEL, x); emit(EV_REL, REL_WHEEL_HI_RES, 120 * x); syn(); }
		else if (sscanf(line, "button %15s %d", b, &x) == 2) { emit(EV_KEY, !strcmp(b, "right") ? BTN_RIGHT : BTN_LEFT, x); syn(); }
		else if (sscanf(line, "key %d %d", &x, &y) == 2) { emit(EV_KEY, x, y); syn(); }
		else if (sscanf(line, "down %d %d %d", &slot, &x, &y) == 3) { finger(slot, id++, PADW * x / 1000, PADH * y / 1000); if (!fingers++) emit(EV_KEY, BTN_TOUCH, 1); syn(); }
		else if (sscanf(line, "up %d", &slot) == 1) { finger(slot, -1, 0, 0); if (!--fingers) emit(EV_KEY, BTN_TOUCH, 0); syn(); }
		else if (sscanf(line, "sleep %d", &x) == 1) usleep(x * 1000);
		else if (!strncmp(line, "tap", 3)) {
			finger(0, id++, PADW / 2, PADH / 2);
			emit(EV_KEY, BTN_TOUCH, 1); emit(EV_KEY, BTN_TOOL_FINGER, 1); syn();
			usleep(40000);
			finger(0, -1, 0, 0);
			emit(EV_KEY, BTN_TOUCH, 0); emit(EV_KEY, BTN_TOOL_FINGER, 0); syn();
		} else if (sscanf(line, "scroll %f", &mm) == 1) {
			const int steps = 40, y0 = PADH / 4;
			const int i0 = id++, i1 = id++;
			for (int i = 0; i <= steps; ++i) {
				const int yy = y0 + (int)(mm * RES * i / steps);
				finger(0, i0, PADW * 2 / 5, yy);
				finger(1, i1, PADW * 3 / 5, yy);
				if (i == 0) { emit(EV_KEY, BTN_TOUCH, 1); emit(EV_KEY, BTN_TOOL_DOUBLETAP, 1); }
				syn();
				usleep(12000);
			}
			finger(0, -1, 0, 0); finger(1, -1, 0, 0);
			emit(EV_KEY, BTN_TOUCH, 0); emit(EV_KEY, BTN_TOOL_DOUBLETAP, 0); syn();
		} else if (sscanf(line, "pinch %f", &mm) == 1) {
			const int steps = 50, half = mm > 1 ? 12 * RES : 25 * RES;      /* połowa odstępu palców na początku */
			const int i0 = id++, i1 = id++;
			for (int i = 0; i <= steps; ++i) {
				const int h = half * (1 + (mm - 1) * i / steps);
				finger(0, i0, PADW / 2 - h, PADH / 2 + h / 2);
				finger(1, i1, PADW / 2 + h, PADH / 2 - h / 2);
				if (i == 0) { emit(EV_KEY, BTN_TOUCH, 1); emit(EV_KEY, BTN_TOOL_DOUBLETAP, 1); }
				syn();
				usleep(12000);
			}
			finger(0, -1, 0, 0); finger(1, -1, 0, 0);
			emit(EV_KEY, BTN_TOUCH, 0); emit(EV_KEY, BTN_TOOL_DOUBLETAP, 0); syn();
		} else if (sscanf(line, "swipe3 %f", &mm) == 1) {
			const int steps = 40, ids[3] = { id, id + 1, id + 2 };
			id += 3;
			for (int i = 0; i <= steps; ++i) {
				for (int f = 0; f < 3; ++f) finger(f, ids[f], PADW / 4 + f * 15 * RES + (int)(mm * RES * i / steps), PADH / 2);
				if (i == 0) { emit(EV_KEY, BTN_TOUCH, 1); emit(EV_KEY, BTN_TOOL_TRIPLETAP, 1); }
				syn();
				usleep(12000);
			}
			for (int f = 0; f < 3; ++f) finger(f, -1, 0, 0);
			emit(EV_KEY, BTN_TOUCH, 0); emit(EV_KEY, BTN_TOOL_TRIPLETAP, 0); syn();
		}
	}
	usleep(300000);
	ioctl(fd, UI_DEV_DESTROY);
	return 0;
}
