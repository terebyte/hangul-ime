#!/usr/bin/python3
"""한글 입력 (hangul-ime) settings app for CardputerZero.

Open it once, turn the input method on and pick the Korean/English toggle
key. After that the toggle key works in every app without opening this
again.

Turning it on writes a user systemd drop-in that preloads libhangul-ime.so
into APPLaunch, then restarts APPLaunch. The toggle key and start mode live
in ~/.config/hangul-ime/config; the library rereads that file when it
changes, so those two need no restart.

The practice box at the bottom runs the same key engine through ctypes, so
typing there behaves like typing in ZClaw.
"""
import array
import ctypes
import fcntl
import mmap
import os
import select
import signal
import struct
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

LIB = '/usr/lib/hangul-ime/libhangul-ime.so'
ENGINE_LIB = os.environ.get('HANGUL_IME_LIB', LIB)  # a dev build can be tried in place
CONFIG = Path.home() / '.config/hangul-ime/config'
DROPIN = Path.home() / '.config/systemd/user/APPLaunch.service.d/90-hangul-ime.conf'
KEYBOARD = '/dev/input/cardputer-zero-internal'
FONT = '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc'
FONT_BOLD = '/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc'
FONT_KR = 1  # index of "Noto Sans CJK KR" in the .ttc

W, H = 320, 170
BG, FG, MUTED, ROW = '#000000', '#ffffff', '#9aa4af', '#1c232b'
GREEN, ACCENT = '#33e06a', '#38d6ff'

PRACTICE = 3  # row index of the practice box

# evdev code -> (plain, with Shift) for the keys the practice box types
_ROWS = [(2, '1234567890-=', '!@#$%^&*()_+'), (16, 'qwertyuiop[]', 'QWERTYUIOP{}'),
         (30, "asdfghjkl;'`", 'ASDFGHJKL:"~'), (43, '\\zxcvbnm,./', '|ZXCVBNM<>?')]
CHARS = {code + i: (a, b) for code, plain, shifted in _ROWS for i, (a, b) in enumerate(zip(plain, shifted))}
CHARS[57] = (' ', ' ')
KEY_BACKSPACE, KEY_LEFTSHIFT, KEY_RIGHTSHIFT = 14, 42, 54
CH_REPLACE = 2


class VKey(ctypes.Structure):
    _fields_ = [('code', ctypes.c_uint32), ('pressed', ctypes.c_int), ('text', ctypes.c_uint32)]


class Practice:
    """A one-line text box fed by the real key engine."""

    def __init__(self, toggle, start):
        self.text = ''
        self.shift = False
        self.lib = ctypes.CDLL(ENGINE_LIB)
        self.lib.hangul_ime_new.restype = ctypes.c_void_p
        self.lib.hangul_ime_new.argtypes = [ctypes.c_int, ctypes.c_int]
        self.lib.hangul_ime_set_toggle.argtypes = [ctypes.c_void_p, ctypes.c_int]
        self.lib.hangul_ime_korean.argtypes = [ctypes.c_void_p]
        self.lib.hangul_ime_key.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int,
                                            ctypes.POINTER(VKey), ctypes.POINTER(ctypes.c_int)]
        self.engine = self.lib.hangul_ime_new(toggle == 'shift+space', start == 'ko')
        self.out = (VKey * 8)()

    def set_toggle(self, toggle):
        self.lib.hangul_ime_set_toggle(self.engine, toggle == 'shift+space')

    def korean(self):
        return bool(self.lib.hangul_ime_korean(self.engine))

    def apply(self, code, pressed, text=0):
        if code in (KEY_LEFTSHIFT, KEY_RIGHTSHIFT):
            self.shift = pressed
        if not pressed:
            return
        if text:
            self.text += chr(text)
        elif code == KEY_BACKSPACE:
            self.text = self.text[:-1]
        elif code in CHARS:
            self.text += CHARS[code][self.shift]

    def key(self, code, pressed):
        n = ctypes.c_int(0)
        verdict = self.lib.hangul_ime_key(self.engine, code, pressed, self.out, ctypes.byref(n))
        if verdict == 0:  # CH_PASS: the app sees the physical key
            self.apply(code, pressed)
        elif verdict == CH_REPLACE:
            for v in self.out[:n.value]:
                self.apply(v.code, v.pressed, v.text)


TOGGLES = [('ctrl+space', 'Ctrl+Space'), ('shift+space', 'Shift+Space')]
STARTS = [('en', '영문'), ('ko', '한글')]


class Bitfield(ctypes.Structure):
    _fields_ = [('offset', ctypes.c_uint32), ('length', ctypes.c_uint32), ('msb_right', ctypes.c_uint32)]


class VarInfo(ctypes.Structure):
    _fields_ = ([(n, ctypes.c_uint32) for n in ('xres', 'yres', 'xres_virtual', 'yres_virtual', 'xoffset',
                                                 'yoffset', 'bits_per_pixel', 'grayscale')]
                + [(n, Bitfield) for n in ('red', 'green', 'blue', 'transp')]
                + [(n, ctypes.c_uint32) for n in ('nonstd', 'activate', 'height', 'width', 'accel_flags',
                                                   'pixclock', 'left_margin', 'right_margin', 'upper_margin',
                                                   'lower_margin', 'hsync_len', 'vsync_len', 'sync', 'vmode',
                                                   'rotate', 'colorspace')]
                + [('reserved', ctypes.c_uint32 * 4)])


class FixInfo(ctypes.Structure):
    _fields_ = [('id', ctypes.c_char * 16), ('smem_start', ctypes.c_ulong), ('smem_len', ctypes.c_uint32),
                ('type', ctypes.c_uint32), ('type_aux', ctypes.c_uint32), ('visual', ctypes.c_uint32),
                ('xpanstep', ctypes.c_uint16), ('ypanstep', ctypes.c_uint16), ('ywrapstep', ctypes.c_uint16),
                ('line_length', ctypes.c_uint32), ('mmio_start', ctypes.c_ulong), ('mmio_len', ctypes.c_uint32),
                ('accel', ctypes.c_uint32), ('capabilities', ctypes.c_uint16), ('reserved', ctypes.c_uint16 * 2)]


class Framebuffer:
    def __init__(self):
        path = '/dev/fb_lcd' if os.path.exists('/dev/fb_lcd') else '/dev/fb0'
        self.fd = os.open(path, os.O_RDWR)
        self.var, self.fix = VarInfo(), FixInfo()
        fcntl.ioctl(self.fd, 0x4600, self.var)  # FBIOGET_VSCREENINFO
        fcntl.ioctl(self.fd, 0x4602, self.fix)  # FBIOGET_FSCREENINFO
        v = self.var
        if (v.xres, v.yres, v.bits_per_pixel) != (W, H, 16):
            os.close(self.fd)
            raise RuntimeError('Unsupported LCD framebuffer format')
        self.memory = mmap.mmap(self.fd, self.fix.smem_len, mmap.MAP_SHARED, mmap.PROT_READ | mmap.PROT_WRITE)
        self.previous = None

    def draw(self, image):
        data = image.tobytes()
        if data == self.previous:
            return
        self.previous = data
        raw = array.array('H', (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
                                for r, g, b in image.getdata())).tobytes()
        for y in range(H):
            start = (y + self.var.yoffset) * self.fix.line_length + self.var.xoffset * 2
            self.memory[start:start + W * 2] = raw[y * W * 2:(y + 1) * W * 2]

    def close(self):
        self.memory.close()
        os.close(self.fd)


def read_config():
    conf = {'toggle': 'ctrl+space', 'start': 'en'}
    try:
        for line in CONFIG.read_text().splitlines():
            key, _, value = line.strip().partition('=')
            if key in conf and value:
                conf[key] = value
    except OSError:
        pass
    return conf


def write_config(conf):
    CONFIG.parent.mkdir(parents=True, exist_ok=True)
    tmp = CONFIG.with_suffix('.tmp')
    tmp.write_text(''.join(f'{k}={v}\n' for k, v in conf.items()))
    tmp.replace(CONFIG)  # the library only rereads on mtime change


def enabled():
    try:
        return LIB in DROPIN.read_text()
    except OSError:
        return False


def set_enabled(on):
    if on:
        DROPIN.parent.mkdir(parents=True, exist_ok=True)
        DROPIN.write_text(f'# written by the 한글 입력 app (hangul-ime)\n[Service]\nEnvironment=LD_PRELOAD={LIB}\n')
    else:
        DROPIN.unlink(missing_ok=True)
    subprocess.run(['systemctl', '--user', 'daemon-reload'], check=False)
    # --no-block: the restart also ends this app, which APPLaunch started.
    subprocess.run(['systemctl', '--user', '--no-block', 'restart', 'APPLaunch.service'], check=False)


def cycle(options, current, step):
    keys = [k for k, _ in options]
    i = keys.index(current) if current in keys else 0
    return keys[(i + step) % len(keys)]


def label(options, current):
    return dict(options).get(current, options[0][1])


class App:
    def __init__(self):
        self.running = True
        self.selected = 0
        self.conf = read_config()
        self.on = enabled()
        self.message = None
        self.practice = Practice(self.conf['toggle'], self.conf['start'])
        self.font = ImageFont.truetype(FONT, 15, index=FONT_KR)
        self.small = ImageFont.truetype(FONT, 12, index=FONT_KR)
        self.title = ImageFont.truetype(FONT_BOLD, 17, index=FONT_KR)

    def rows(self):
        return [
            ('한글 입력기', '켜짐' if self.on else '꺼짐'),
            ('한/영 전환 키', label(TOGGLES, self.conf['toggle'])),
            ('시작 모드', label(STARTS, self.conf['start'])),
        ]

    def render(self):
        img = Image.new('RGB', (W, H), BG)
        d = ImageDraw.Draw(img)
        d.text((10, 6), '한글 입력', font=self.title, fill=FG)
        status, color = ('켜짐', GREEN) if self.on else ('꺼짐', MUTED)
        tw = d.textlength(status, font=self.small)
        d.text((W - 10 - tw, 10), status, font=self.small, fill=color)
        if self.message:
            for i, line in enumerate(self.message):
                d.text((10, 50 + i * 24), line, font=self.font, fill=FG)
            return img
        for i, (name, value) in enumerate(self.rows()):
            y = 32 + i * 27
            if i == self.selected:
                d.rounded_rectangle((6, y, W - 6, y + 25), radius=6, fill=ROW)
            d.text((14, y + 2), name, font=self.font, fill=FG)
            vw = d.textlength(value, font=self.font)
            vc = (GREEN if self.on else MUTED) if i == 0 else ACCENT
            d.text((W - 14 - vw, y + 2), value, font=self.font, fill=vc)
        self.render_practice(d, 116)
        hint = ('Esc 목록으로   ' + label(TOGGLES, self.conf['toggle']) + ' 한/영' if self.selected == PRACTICE
                else 'FX ↑↓ 고르기   ZC Enter 바꾸기   Esc 나가기')
        d.text((10, H - 20), hint, font=self.small, fill=MUTED)
        return img

    def render_practice(self, d, y):
        focused = self.selected == PRACTICE
        d.rounded_rectangle((6, y, W - 6, y + 28), radius=6, fill=ROW,
                            outline=ACCENT if focused else None, width=1)
        mode = '한' if self.practice.korean() else 'A'
        d.text((W - 30, y + 4), mode, font=self.font, fill=ACCENT)
        text = self.practice.text
        if not text and not focused:
            d.text((14, y + 4), '입력 연습', font=self.font, fill=MUTED)
            return
        room = W - 50 - 14
        while text and d.textlength(text, font=self.font) > room:
            text = text[1:]  # keep the end in view
        d.text((14, y + 4), text, font=self.font, fill=FG)
        if focused:
            x = 14 + d.textlength(text, font=self.font) + 1
            d.line((x, y + 6, x, y + 22), fill=FG, width=1)

    def change(self, step):
        if self.selected == 0:
            self.on = not self.on
            self.message = (['한글 입력기를 켭니다.', f'{label(TOGGLES, self.conf["toggle"])}로 한/영을 바꿉니다.',
                             '런처를 다시 시작합니다...'] if self.on else
                            ['한글 입력기를 끕니다.', '런처를 다시 시작합니다...'])
            write_config(self.conf)
            return True  # apply after the message is on screen
        key = ('toggle', TOGGLES) if self.selected == 1 else ('start', STARTS)
        self.conf[key[0]] = cycle(key[1], self.conf[key[0]], step)
        write_config(self.conf)
        self.practice.set_toggle(self.conf['toggle'])
        return False

    def key(self, code, pressed):
        """Returns True when the launcher must be restarted."""
        if self.selected == PRACTICE:
            if pressed and code in (1, 103):  # Esc or Up leaves the box
                self.selected = PRACTICE - 1
            else:
                self.practice.key(code, pressed)
            return False
        if not pressed:
            return False
        # F/X/Z/C and ;/./,// work as Up/Down/Left/Right, like other CardputerZero apps
        code = {33: 103, 39: 103, 45: 108, 52: 108, 44: 105, 51: 105, 46: 106, 53: 106}.get(code, code)
        if code in (1, 41):  # Esc or bare backtick
            self.running = False
        elif code == 103:
            self.selected = (self.selected - 1) % (PRACTICE + 1)
        elif code == 108:
            self.selected = (self.selected + 1) % (PRACTICE + 1)
        elif code in (105, 106, 28, 57):  # Left, Right, Enter, Space
            return self.change(-1 if code == 105 else 1)
        return False


def run():
    app = App()
    frame = Framebuffer()
    keyboard = os.open(KEYBOARD if os.path.exists(KEYBOARD) else '/dev/input/event3', os.O_RDONLY | os.O_NONBLOCK)
    # No EVIOCGRAB: APPLaunch keeps its emergency return shortcut.
    event = struct.Struct('llHHi')
    signal.signal(signal.SIGTERM, lambda *_: setattr(app, 'running', False))
    signal.signal(signal.SIGINT, lambda *_: setattr(app, 'running', False))
    try:
        while app.running:
            frame.draw(app.render())
            ready, _, _ = select.select([keyboard], [], [], 0.25)
            if not ready:
                continue
            data = os.read(keyboard, event.size * 64)
            for offset in range(0, len(data) - event.size + 1, event.size):
                _, _, kind, code, value = event.unpack_from(data, offset)
                if kind == 1 and value in (0, 1) and app.key(code, value == 1):
                    frame.draw(app.render())
                    time.sleep(1.5)
                    set_enabled(app.on)
                    app.running = False
                    break
    finally:
        os.close(keyboard)
        frame.close()


if __name__ == '__main__':
    sys.exit(run())
