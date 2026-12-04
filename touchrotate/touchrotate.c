// Rotates the DragonTouch TM 21 touchscreen's coordinates to match the display.
//
// The digitizer reports its axes rotated 90 degrees from the landscape display:
// raw X runs top to bottom and raw Y runs right to left. The stock firmware
// corrected this with Allwinner-specific patches to Android's InputReader
// (ro.input_flinger.primary_touch.rotation). Generic system images lack those
// patches, and Android has no configuration for rotating a touchscreen
// independently of the display. This grabs the real touchscreen exclusively
// and re-emits its events through uinput with the axes swapped and the new X
// inverted. Both raw axes share the same range, so no rescaling is needed.
//
// Built freestanding (no libc) because no ARM Linux libc is available on the
// build machine; it only needs a handful of syscalls.
//
// Usage: touchrotate

typedef unsigned char u8;
typedef unsigned short u16;
typedef int s32;
typedef unsigned int u32;

// ARM EABI syscall numbers.
#define SYS_exit 1
#define SYS_read 3
#define SYS_write 4
#define SYS_open 5
#define SYS_close 6
#define SYS_ioctl 54

static long syscall3(long n, long a, long b, long c) {
  register long r0 asm("r0") = a;
  register long r1 asm("r1") = b;
  register long r2 asm("r2") = c;
  register long r7 asm("r7") = n;
  asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
  return r0;
}

#define sys_read(fd, buf, len) syscall3(SYS_read, fd, (long)(buf), len)
#define sys_write(fd, buf, len) syscall3(SYS_write, fd, (long)(buf), len)
#define sys_open(path, flags) syscall3(SYS_open, (long)(path), flags, 0)
#define sys_close(fd) syscall3(SYS_close, fd, 0, 0)
#define sys_ioctl(fd, req, arg) syscall3(SYS_ioctl, fd, req, (long)(arg))

__attribute__((noreturn)) static void sys_exit(int code) {
  syscall3(SYS_exit, code, 0, 0);
  for (;;) {
  }
}

void *memset(void *d, int c, unsigned long n) {
  u8 *p = d;
  while (n--) *p++ = (u8)c;
  return d;
}

void *memcpy(void *d, const void *s, unsigned long n) {
  u8 *p = d;
  const u8 *q = s;
  while (n--) *p++ = *q++;
  return d;
}

#define O_RDONLY 0
#define O_WRONLY 1
#define O_NONBLOCK 04000

// ioctl encoding (asm-generic).
#define IOC(dir, type, nr, size) \
  (((dir) << 30) | ((size) << 16) | ((type) << 8) | (nr))
#define IOC_NONE 0
#define IOC_WRITE 1
#define IOC_READ 2

#define EVIOCGID IOC(IOC_READ, 'E', 0x02, 8)
#define EVIOCGNAME(len) IOC(IOC_READ, 'E', 0x06, len)
#define EVIOCGPROP(len) IOC(IOC_READ, 'E', 0x09, len)
#define EVIOCGBIT(ev, len) IOC(IOC_READ, 'E', 0x20 + (ev), len)
#define EVIOCGABS(abs) IOC(IOC_READ, 'E', 0x40 + (abs), 24)
#define EVIOCGRAB IOC(IOC_WRITE, 'E', 0x90, 4)

#define UI_DEV_CREATE IOC(IOC_NONE, 'U', 1, 0)
#define UI_SET_EVBIT IOC(IOC_WRITE, 'U', 100, 4)
#define UI_SET_KEYBIT IOC(IOC_WRITE, 'U', 101, 4)
#define UI_SET_ABSBIT IOC(IOC_WRITE, 'U', 103, 4)
#define UI_SET_MSCBIT IOC(IOC_WRITE, 'U', 104, 4)
#define UI_SET_PROPBIT IOC(IOC_WRITE, 'U', 110, 4)

#define EV_KEY 0x01
#define EV_ABS 0x03
#define EV_MSC 0x04
#define EV_CNT 0x20
#define KEY_CNT 0x300
#define ABS_CNT 0x40
#define MSC_CNT 0x08
#define PROP_CNT 0x20
#define TOUCHSCREEN_NAME "hid-over-i2c 2575:0001"

#define ABS_X 0x00
#define ABS_Y 0x01
#define ABS_MT_POSITION_X 0x35
#define ABS_MT_POSITION_Y 0x36

struct input_event {
  u32 sec, usec;
  u16 type, code;
  s32 value;
};

struct input_id {
  u16 bustype, vendor, product, version;
};

struct input_absinfo {
  s32 value, minimum, maximum, fuzz, flat, resolution;
};

struct uinput_user_dev {
  char name[80];
  struct input_id id;
  u32 ff_effects_max;
  s32 absmax[ABS_CNT], absmin[ABS_CNT], absfuzz[ABS_CNT], absflat[ABS_CNT];
};

static int test_bit(const u8 *bits, int n) { return bits[n / 8] & (1 << (n % 8)); }

__attribute__((noreturn)) static void fail(const char *msg) {
  int len = 0;
  while (msg[len]) len++;
  sys_write(2, msg, len);
  sys_exit(1);
}

static int streq(const char *a, const char *b) {
  while (*a && *a == *b) a++, b++;
  return *a == *b;
}

// Input device numbering can change between boots, so find it by name.
static int open_device(const char *name) {
  char path[] = "/dev/input/event00";
  for (int n = 0; n < 32; n++) {
    char *digits = path + 16;
    if (n < 10) {
      digits[0] = '0' + n;
      digits[1] = 0;
    } else {
      digits[0] = '0' + n / 10;
      digits[1] = '0' + n % 10;
    }
    int fd = sys_open(path, O_RDONLY);
    if (fd < 0) continue;
    char found[128];
    memset(found, 0, sizeof found);
    sys_ioctl(fd, EVIOCGNAME(sizeof found - 1), found);
    if (streq(found, name)) return fd;
    sys_close(fd);
  }
  fail("touchrotate: input device not found\n");
}

static int run(const char *name) {
  int in = open_device(name);
  int out = sys_open("/dev/uinput", O_WRONLY | O_NONBLOCK);
  if (out < 0) fail("touchrotate: cannot open /dev/uinput\n");

  struct uinput_user_dev dev;
  memset(&dev, 0, sizeof dev);
  memcpy(dev.name, "touchrotate", 12);
  sys_ioctl(in, EVIOCGID, &dev.id);
  dev.id.version ^= 0x8000;  // distinguishes it from the real device

  u8 bits[KEY_CNT / 8];
  memset(bits, 0, sizeof bits);
  sys_ioctl(in, EVIOCGBIT(0, EV_CNT / 8), bits);
  for (int ev = 0; ev < EV_CNT; ev++)
    if (test_bit(bits, ev)) sys_ioctl(out, UI_SET_EVBIT, ev);

  memset(bits, 0, sizeof bits);
  sys_ioctl(in, EVIOCGBIT(EV_KEY, KEY_CNT / 8), bits);
  for (int k = 0; k < KEY_CNT; k++)
    if (test_bit(bits, k)) sys_ioctl(out, UI_SET_KEYBIT, k);

  memset(bits, 0, sizeof bits);
  sys_ioctl(in, EVIOCGBIT(EV_MSC, MSC_CNT / 8), bits);
  for (int m = 0; m < MSC_CNT; m++)
    if (test_bit(bits, m)) sys_ioctl(out, UI_SET_MSCBIT, m);

  memset(bits, 0, sizeof bits);
  sys_ioctl(in, EVIOCGPROP(PROP_CNT / 8), bits);
  for (int p = 0; p < PROP_CNT; p++)
    if (test_bit(bits, p)) sys_ioctl(out, UI_SET_PROPBIT, p);

  s32 absmin[ABS_CNT], absmax[ABS_CNT];
  memset(bits, 0, sizeof bits);
  sys_ioctl(in, EVIOCGBIT(EV_ABS, ABS_CNT / 8), bits);
  for (int a = 0; a < ABS_CNT; a++) {
    if (!test_bit(bits, a)) continue;
    struct input_absinfo info;
    sys_ioctl(in, EVIOCGABS(a), &info);
    sys_ioctl(out, UI_SET_ABSBIT, a);
    dev.absmin[a] = absmin[a] = info.minimum;
    dev.absmax[a] = absmax[a] = info.maximum;
    dev.absfuzz[a] = info.fuzz;
    dev.absflat[a] = info.flat;
  }

  if (sys_write(out, &dev, sizeof dev) != sizeof dev) fail("touchrotate: uinput setup failed\n");
  if (sys_ioctl(out, UI_DEV_CREATE, 0) < 0) fail("touchrotate: uinput create failed\n");
  if (sys_ioctl(in, EVIOCGRAB, 1) < 0) fail("touchrotate: cannot grab input device\n");

  struct input_event events[64];
  for (;;) {
    long n = sys_read(in, events, sizeof events);
    if (n <= 0) fail("touchrotate: input device read failed\n");
    int count = n / sizeof events[0];
    for (int i = 0; i < count; i++) {
      struct input_event *e = &events[i];
      if (e->type != EV_ABS) continue;
      if (e->code == ABS_X) {
        e->code = ABS_Y;
      } else if (e->code == ABS_MT_POSITION_X) {
        e->code = ABS_MT_POSITION_Y;
      } else if (e->code == ABS_Y || e->code == ABS_MT_POSITION_Y) {
        e->value = absmin[e->code] + absmax[e->code] - e->value;
        e->code = e->code == ABS_Y ? ABS_X : ABS_MT_POSITION_X;
      }
    }
    sys_write(out, events, count * sizeof events[0]);
  }
}

__attribute__((naked, noreturn)) void _start(void) {
  asm volatile("bl start_c\n");
}

__attribute__((noreturn, used)) void start_c(void) {
  sys_exit(run(TOUCHSCREEN_NAME));
}
