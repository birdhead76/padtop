// SPDX-License-Identifier: MIT
/* GNOME에 "태블릿 모드" 스위치가 켜져 있다고 알린다(자동 회전, 화면 키보드용).
 * GNOME은 이 스위치가 없으면 포인터가 하나라도 있을 때 자동 회전을 끈다. */
#include <fcntl.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(void)
{
	struct uinput_setup s = { .id = { .bustype = BUS_VIRTUAL, .vendor = 1, .product = 1 } };
	struct input_event ev[2] = {
		{ .type = EV_SW, .code = SW_TABLET_MODE, .value = 1 },
		{ .type = EV_SYN, .code = SYN_REPORT },
	};
	int fd = open("/dev/uinput", O_RDWR | O_CLOEXEC);

	strcpy(s.name, "TB371FC Tablet Mode");
	if (fd < 0 || ioctl(fd, UI_SET_EVBIT, EV_SW) || ioctl(fd, UI_SET_SWBIT, SW_TABLET_MODE)
	    || ioctl(fd, UI_DEV_SETUP, &s) || ioctl(fd, UI_DEV_CREATE)) {
		perror("uinput");
		return 1;
	}
	if (write(fd, ev, sizeof(ev)) != sizeof(ev)) {
		perror("write");
		return 1;
	}
	for (;;)
		pause();
}
