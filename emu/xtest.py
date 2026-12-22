#!/usr/bin/env python3
"""Minimal X11 input injection for driving the emulator window (no xdotool needed), with a safety guard.

  emu/xtest.py find <title substring>              -> window id of the first matching window
  emu/xtest.py shot <window id> <out.png>          -> screenshot of that window only (ImageMagick `import`)
  emu/xtest.py shotpop <window id> <out.png>       -> same rectangle cut from the screen (popup menus and dialogs show)
  emu/xtest.py focus <window id>                   -> click the window's title area so it becomes active
  emu/xtest.py key <window id> <combo> ...         -> e.g. ctrl+o  Return  Escape  alt+f  Down
  emu/xtest.py hold <window id> <key> <seconds>    -> hold one key down
  emu/xtest.py type <window id> <text>             -> types text (ASCII)
  emu/xtest.py click <window id> <x> <y> [button]  -> click at x, y relative to the window's top left
  emu/xtest.py size <window id> <w> <h>            -> resize the window (Xlib XResizeWindow; the menu helpers in eden.sh
                                                      read pixel positions, so tests run at one size)

`find` only returns Eden's windows (by window class: other programs can have the game's name in their title too), and every
command that sends input or takes a picture checks the class again; input also needs <window id> to be the ACTIVE window
(_NET_ACTIVE_WINDOW). So keystrokes can never land in another application, nor its window in a screenshot.
"""
import ctypes
import re
import subprocess
import sys
import time

X11 = ctypes.CDLL("libX11.so.6")
XTST = ctypes.CDLL("libXtst.so.6")
X11.XOpenDisplay.restype = ctypes.c_void_p
X11.XStringToKeysym.restype = ctypes.c_ulong
X11.XKeysymToKeycode.restype = ctypes.c_ubyte
X11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
X11.XFlush.argtypes = [ctypes.c_void_p]
X11.XStringToKeysym.argtypes = [ctypes.c_char_p]
XTST.XTestFakeKeyEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
XTST.XTestFakeButtonEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
XTST.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_ulong]
HOLD = 0.12
DPY = X11.XOpenDisplay(None)
if not DPY:
    sys.exit("cannot open the X display")

NAMES = {" ": "space", "/": "slash", "-": "minus", ".": "period", "_": "underscore", "[": "bracketleft", "]": "bracketright",
         "(": "parenleft", ")": "parenright", ":": "colon", "~": "asciitilde", ",": "comma", "+": "plus", "=": "equal"}
SHIFTED = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ_()~:+")


def sh(*cmd):
    return subprocess.run(cmd, capture_output=True, text=True).stdout


def active_window():
    m = re.search(r"window id # (0x[0-9a-f]+)", sh("xprop", "-root", "_NET_ACTIVE_WINDOW"))
    return int(m.group(1), 16) if m else 0


def geometry(win):
    out = sh("xwininfo", "-id", str(win))
    x = int(re.search(r"Absolute upper-left X:\s+(-?\d+)", out).group(1))
    y = int(re.search(r"Absolute upper-left Y:\s+(-?\d+)", out).group(1))
    w = int(re.search(r"Width:\s+(\d+)", out).group(1))
    h = int(re.search(r"Height:\s+(\d+)", out).group(1))
    return x, y, w, h


def is_eden(win):
    m = re.search(r"WM_CLASS\(STRING\) = (.*)", sh("xprop", "-id", str(win), "WM_CLASS"))
    return m is not None and "eden" in m.group(1).lower()


def need_active(win):
    if active_window() != win:
        sys.exit("refusing to send input: window 0x%x is not the active window (0x%x is)" % (win, active_window()))


def keycode(name):
    ks = X11.XStringToKeysym(name.encode())
    if not ks:
        sys.exit("unknown key name " + name)
    return X11.XKeysymToKeycode(DPY, ks)


def press(names):
    codes = [keycode(n) for n in names]
    for c in codes:
        XTST.XTestFakeKeyEvent(DPY, c, 1, 0)
    X11.XFlush(DPY)
    time.sleep(HOLD)   # the game polls the pad once a frame: hold the key for several frames
    for c in reversed(codes):
        XTST.XTestFakeKeyEvent(DPY, c, 0, 0)
    X11.XFlush(DPY)
    time.sleep(0.05)


def mods(combo):
    parts = combo.split("+")
    alias = {"ctrl": "Control_L", "alt": "Alt_L", "shift": "Shift_L", "super": "Super_L"}
    return [alias.get(p.lower(), p) for p in parts[:-1]], parts[-1]


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    cmd = sys.argv[1]
    if cmd == "find":
        want = sys.argv[2].lower()
        for line in sh("xwininfo", "-root", "-tree").splitlines():
            m = re.match(r'\s+(0x[0-9a-f]+) "(.*?)":', line)
            if m and want in m.group(2).lower() and "1x1" not in line and "10x10" not in line and is_eden(int(m.group(1), 16)):
                print(m.group(1))
                return 0
        return 2
    win = int(sys.argv[2], 16)
    if not is_eden(win):
        sys.exit("refusing: window 0x%x is not Eden's" % win)
    if cmd == "size":
        x11 = ctypes.CDLL("libX11.so.6")
        x11.XOpenDisplay.restype = ctypes.c_void_p
        dpy = x11.XOpenDisplay(None)
        if not dpy:
            return 1
        x11.XResizeWindow(ctypes.c_void_p(dpy), ctypes.c_ulong(win), ctypes.c_uint(int(sys.argv[3])), ctypes.c_uint(int(sys.argv[4])))
        x11.XFlush(ctypes.c_void_p(dpy))
        x11.XCloseDisplay(ctypes.c_void_p(dpy))
        return 0
    if cmd == "shot":
        subprocess.run(["import", "-window", sys.argv[2], sys.argv[3]], check=True)
        return 0
    x0, y0, w, h = geometry(win)
    if cmd == "shotpop":   # the window's rectangle cut from the screen, so its popup menus / dialogs show too
        subprocess.run(["import", "-window", "root", "-crop", "%dx%d+%d+%d" % (w, h, x0, y0), "+repage", sys.argv[3]], check=True)
        return 0
    if cmd == "focus":   # ask the window manager to activate the window (no clicks: another window may cover this one)
        class ClientMessage(ctypes.Structure):
            _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send_event", ctypes.c_int),
                        ("display", ctypes.c_void_p), ("window", ctypes.c_ulong), ("message_type", ctypes.c_ulong),
                        ("format", ctypes.c_int), ("data", ctypes.c_long * 5), ("pad", ctypes.c_char * 80)]
        X11.XInternAtom.restype = ctypes.c_ulong
        X11.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
        X11.XDefaultRootWindow.restype = ctypes.c_ulong
        X11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
        X11.XSendEvent.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_long, ctypes.c_void_p]
        ev = ClientMessage()
        ev.type = 33   # ClientMessage
        ev.send_event = 1
        ev.display = DPY
        ev.window = win
        ev.message_type = X11.XInternAtom(DPY, b"_NET_ACTIVE_WINDOW", 0)
        ev.format = 32
        ev.data[0] = 2   # source: pager, so the window manager doesn't just flag the window as wanting attention
        X11.XSendEvent(DPY, X11.XDefaultRootWindow(DPY), 0, (1 << 20) | (1 << 19), ctypes.byref(ev))   # SubstructureRedirect | Notify
        X11.XFlush(DPY)
        time.sleep(0.4)
        print("active: 0x%x" % active_window())
        return 0
    need_active(win)
    if cmd == "key":
        for combo in sys.argv[3:]:
            m, k = mods(combo)
            press(m + [k])
    elif cmd == "hold":   # hold a key for N seconds (e.g. c = A: accelerate on every mirrored pad)
        codes = [keycode(sys.argv[3])]
        XTST.XTestFakeKeyEvent(DPY, codes[0], 1, 0)
        X11.XFlush(DPY)
        time.sleep(float(sys.argv[4]))
        XTST.XTestFakeKeyEvent(DPY, codes[0], 0, 0)
        X11.XFlush(DPY)
    elif cmd == "type":
        for ch in sys.argv[3]:
            name = NAMES.get(ch, ch)
            press((["Shift_L"] if ch in SHIFTED else []) + [name])
    elif cmd == "click":
        px, py = int(sys.argv[3]), int(sys.argv[4])
        b = int(sys.argv[5]) if len(sys.argv) > 5 else 1
        XTST.XTestFakeMotionEvent(DPY, -1, x0 + px, y0 + py, 0)
        XTST.XTestFakeButtonEvent(DPY, b, 1, 0)
        XTST.XTestFakeButtonEvent(DPY, b, 0, 0)
        X11.XFlush(DPY)
        time.sleep(0.2)
    else:
        sys.exit("unknown command " + cmd)
    return 0


if __name__ == "__main__":
    sys.exit(main())
