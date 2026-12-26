#!/bin/bash
# Folia launcher for H700 handhelds: Xorg fbdev + XTest input bridge + PipeWire + Electron.
BASE="$(cd "$(dirname "$0")" && pwd)"
APPDIR="$BASE/app"
HOME_DIR="$BASE/home"
RUNDIR="/tmp/folia-pad"
LOG="$BASE/folia-launch.log"
export DISPLAY=:1
export HOME="$HOME_DIR"
export XDG_CONFIG_HOME="$HOME_DIR/.config"
export XDG_DATA_HOME="$HOME_DIR/.local/share"
export XDG_CACHE_HOME="$HOME_DIR/.cache"
export XDG_RUNTIME_DIR="$RUNDIR"
export DBUS_SESSION_BUS_ADDRESS="${DBUS_SESSION_BUS_ADDRESS:-unix:path=/run/user/0/bus}"
# system：不禁用硬件加速（Electron 不调 disableHardwareAcceleration），再由下面的 Mali EGL shim + ANGLE gl-egl 提供 WebGL。
# 设为 software 可一键回退到纯 CPU 软件渲染（WebGL 不可用，diorama 等 WebGL 样式会崩）。
export FOLIA_LINUX_GRAPHICS_MODE="${FOLIA_LINUX_GRAPHICS_MODE:-system}"
export ELECTRON_ENABLE_LOGGING=1
export PULSE_SERVER="unix:$RUNDIR/pulse/native"
export SDL_AUDIODRIVER=alsa
export NO_AT_BRIDGE=1
export FOLIA_QUIT_FILE="$RUNDIR/quit"

mkdir -p "$HOME_DIR" "$RUNDIR/pulse" "$BASE/bin"
chmod 700 "$RUNDIR" "$RUNDIR/pulse" 2>/dev/null
rm -f "$RUNDIR/quit"
exec >> "$LOG" 2>&1
echo "[folia] start $(date)"
# 由 muOS 前端(dmenu_ln 的 sh /tmp/.next)启动时，本进程在 launcher.service cgroup 内；
# 此时 muos2 已退出，绝不能再 systemctl stop launcher（systemd 会杀掉本 cgroup 里的自己）。
IN_FRONTEND=0
case "$(cat /proc/self/cgroup 2>/dev/null)" in *launcher.service*) IN_FRONTEND=1;; esac
echo "[folia] in_frontend_cgroup=$IN_FRONTEND"
HANDOFF=0

cleanup() {
    if [ "$HANDOFF" = 1 ]; then echo "[folia] handoff to frontend; skipping cleanup"; return 0; fi
    echo "[folia] cleanup"
    [ -n "$PADPID" ] && kill "$PADPID" 2>/dev/null
    [ -n "$APPPID" ] && kill "$APPPID" 2>/dev/null && sleep 1
    [ -n "$APPPID" ] && kill -9 "$APPPID" 2>/dev/null
    pkill -f "$APPDIR/folia-major" 2>/dev/null
    if [ -n "$XPID" ]; then
        kill "$XPID" 2>/dev/null
        for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do kill -0 "$XPID" 2>/dev/null || break; sleep 0.2; done
    fi
    if [ -x "$BASE/bin/fbtool" ] && [ -f "$RUNDIR/fbvar.bin" ]; then "$BASE/bin/fbtool" restore "$RUNDIR/fbvar.bin" >/dev/null 2>&1 || true; fi
    [ -n "$PAPID" ] && kill "$PAPID" 2>/dev/null
    [ -n "$MSID" ] && kill "$MSID" 2>/dev/null
    [ -n "$PWID" ] && kill "$PWID" 2>/dev/null
    [ -n "$PADXID" ] && kill "$PADXID" 2>/dev/null
    [ -n "$UPDPID" ] && kill "$UPDPID" 2>/dev/null
    if [ -f "$BASE/update.py" ] && command -v python3 >/dev/null 2>&1; then python3 "$BASE/update.py" apply >/dev/null 2>&1 || true; fi
    rm -f "$RUNDIR/quit"
    sync
    if [ "$IN_FRONTEND" = 1 ]; then
        echo "[folia] leaving frontend launcher running (dmenu_ln loop will restart muos2)"
    else
        echo "[folia] restoring launcher"
        timeout 30 systemctl start launcher 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

# 1. 若从 SSH 启动，停掉 muOS 前端释放 fb0；若在前端 cgroup 内则跳过
if [ "$IN_FRONTEND" = 1 ]; then
    echo "[folia] launched from muOS frontend; skip stopping launcher"
    for i in 1 2 3 4 5 6 7 8 9 10; do pidof muos2.bin >/dev/null 2>&1 || break; sleep 0.2; done
elif pidof muos2.bin >/dev/null 2>&1 && [ -f /mnt/vendor/ctrl/dmenu_ln ]; then
    # Started from outside the frontend (SSH). Never kill muos2 hard: a hard-killed muos2 leaves
    # the console VT in use and the next muos2 lands on tty3 waiting for a VT switch that never
    # completes (black screen). Hand off through muOS's own /tmp/.next mechanism instead.
    echo "[folia] started outside the frontend; handing off through muOS /tmp/.next"
    printf 'exec bash "%s/launcher.sh"\n' "$BASE" > /tmp/.next
    chmod 777 /tmp/.next
    HANDOFF=1
    kill -TERM $(pidof muos2.bin | awk '{print $1}') 2>/dev/null
    exit 0
else
    timeout 20 systemctl stop launcher 2>/dev/null || true
    pkill -9 -x muos2.bin 2>/dev/null || true
    pkill -9 -x dmenu.bin 2>/dev/null || true
    sleep 0.5
fi

# 2. Xorg on fbdev：保存/还原 fb0 var（避免驱动残留异常的 var）
if [ -x "$BASE/bin/fbtool" ]; then "$BASE/bin/fbtool" save "$RUNDIR/fbvar.bin" >/dev/null 2>&1 || true; fi
/usr/lib/xorg/Xorg :1 -noreset -novtswitch -sharevts -dpms -s off -config "$BASE/xorg-fb.conf" -logfile "$BASE/xorg.log" &
XPID=$!
for i in $(seq 1 40); do if DISPLAY=:1 xdpyinfo >/dev/null 2>&1; then break; fi; sleep 0.25; done
if ! DISPLAY=:1 xdpyinfo >/dev/null 2>&1; then echo "[folia] Xorg failed to start"; exit 1; fi
echo "[folia] Xorg ready pid=$XPID"

# 3. audio: PipeWire + pipewire-pulse (PulseAudio compatible)
AUDIO_STARTED=0
if command -v pipewire >/dev/null 2>&1; then
    pipewire > "$BASE/pipewire.log" 2>&1 & PWID=$!
    sleep 0.6
    if command -v pipewire-media-session >/dev/null 2>&1; then pipewire-media-session > "$BASE/media-session.log" 2>&1 & MSID=$!; sleep 0.4; fi
    if command -v pipewire-pulse >/dev/null 2>&1; then pipewire-pulse > "$BASE/pipewire-pulse.log" 2>&1 & PAPID=$!; sleep 1.2; AUDIO_STARTED=1;
        pactl set-default-sink alsa_output.platform-soc_03000000_codec_mach.stereo-fallback 2>/dev/null || true
        echo "[folia] audio sinks: $(pactl list short sinks 2>/dev/null | tr '\n' ';')"
    fi
elif command -v pulseaudio >/dev/null 2>&1; then
    pulseaudio --daemonize=no --exit-idle-time=-1 --system=false --load="module-native-protocol-unix" > "$BASE/pulseaudio.log" 2>&1 & PAPID=$!
    sleep 1; AUDIO_STARTED=1
fi
[ "$AUDIO_STARTED" = 1 ] && echo "[folia] audio server started" || echo "[folia] no pulse server, relying on Chromium ALSA fallback"

# 4. input bridge
if [ -x "$BASE/bin/folia-inputd" ]; then
    "$BASE/bin/folia-inputd" --display :1 --evdev /dev/input/event1 --quit-file "$RUNDIR/quit" &
    PADPID=$!
    echo "[folia] inputd pid=$PADPID"
else
    echo "[folia] WARNING inputd missing"
fi

# 5. Folia
cd "$APPDIR" || exit 1
BIN="$APPDIR/folia-major"
[ -x "$BIN" ] || BIN="$APPDIR/folia"
[ -x "$BIN" ] || BIN="$APPDIR/folia-major-linux-arm64"
if [ ! -x "$BIN" ]; then echo "[folia] executable not found in $APPDIR"; ls -l "$APPDIR" 2>/dev/null; exit 1; fi
# 5a. Mali-G31 GPU：/opt/folia-mali/libEGL.so.1 是 EGL shim（转发到系统 /lib/libmali.so.0，并补上 ANGLE 需要的 eglGetPlatformDisplayEXT）。
# 系统原生的 libEGL 包装库在 X11 下会把 X Display 指针传给 fbdev winsys 导致 eglGetDisplay 失败；shim 统一改用 EGL_DEFAULT_DISPLAY。
MALI_DIR=/opt/folia-mali
if [ ! -f "$MALI_DIR/libEGL.so.1" ] && [ -f "$BASE/bin/eglshim.so" ]; then
    mkdir -p "$MALI_DIR" 2>/dev/null
    cp "$BASE/bin/eglshim.so" "$MALI_DIR/libEGL.so.1" && chmod 755 "$MALI_DIR/libEGL.so.1"
    ln -sf /lib/libmali.so.0.20.0 "$MALI_DIR/libmali.so.0" 2>/dev/null
    ln -sf /lib/libGLESv2.so.2.1.0 "$MALI_DIR/libGLESv2.so.2" 2>/dev/null
fi
GLFLAGS=""
if [ "$FOLIA_LINUX_GRAPHICS_MODE" = system ] && [ -f "$MALI_DIR/libEGL.so.1" ]; then
    export LD_LIBRARY_PATH="$MALI_DIR${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    GLFLAGS="--use-gl=angle --use-angle=gl-egl --ignore-gpu-blocklist"
    echo "[folia] mali egl shim enabled ($MALI_DIR)"
else
    echo "[folia] no mali egl shim for this mode; launching without GPU flags"
fi
echo "[folia] launching $BIN"
"$BIN" --no-sandbox --ozone-platform=x11 --force-device-scale-factor=0.6 --disable-features=WaylandWindowDecorations $GLFLAGS "$@" &
APPPID=$!
if [ -f "$BASE/update.py" ] && command -v python3 >/dev/null 2>&1; then python3 "$BASE/update.py" check >/dev/null 2>&1 & UPDPID=$!; fi

# 6. wait for app or inputd quit request
while kill -0 "$APPPID" 2>/dev/null; do
    if [ -f "$RUNDIR/quit" ]; then echo "[folia] quit requested by inputd"; kill "$APPPID" 2>/dev/null; break; fi
    sleep 0.3
done
wait "$APPPID" 2>/dev/null
echo "[folia] app exited"
exit 0