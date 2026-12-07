# Hangul IME for CardputerZero

Korean (Hangul) input for the M5Stack CardputerZero launcher (APPLaunch) and
the apps it starts, such as ZClaw. 2-set (Dubeolsik) layout.

CardputerZero 런처와 ZClaw 같은 앱에서 두벌식으로 한글을 입력합니다.

## Use

1. Install **Hangul IME** from the AppStore (share code `KRKO`).
2. Open the **Hangul** app once, turn it on, and pick the toggle key
   (Ctrl+Space or Shift+Space). The launcher restarts.
3. Press the toggle key in any text field to switch Korean/English.

The app also has a practice box. In the list, F/X move up/down and Z/C/Enter
change a value; in the practice box, Esc or Up returns to the list.

## How it works

`libhangul-ime.so` is preloaded into APPLaunch (`LD_PRELOAD`, through a user
systemd drop-in that the app writes). It wraps the libinput and xkbcommon
functions the launcher's keyboard thread calls, and replaces key events with
composed Hangul characters. Apps that read text (`LV_EVENT_KEYBOARD`) get
Hangul; apps that read only key codes (`LV_EVENT_KEY`) do not.

- `src/hangul.c`: Dubeolsik composition
- `src/engine.c`: key decisions (toggle, Shift, Backspace while composing)
- `src/bridge.c`: the preload wrappers
- `src/api.c`: a small C API the settings app uses for the practice box
- `app/app.py`: settings app (framebuffer + evdev)

## Build

```sh
make test                     # host tests, any platform
sh packaging/build-deb.sh     # on the device: builds build/hangul-ime_<ver>_arm64.deb
```

## Turn off by hand

```sh
rm ~/.config/systemd/user/APPLaunch.service.d/90-hangul-ime.conf
systemctl --user daemon-reload && systemctl --user restart APPLaunch
```

## License

MIT
