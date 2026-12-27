# Folia 掌机移植（folia-pocket / H700）

面向开源 Linux 掌机（Anbernic RG34XX-SP 等 H700 机型：720×480 fbdev、无 DRM、无桌面的 muOS 前端）的 Folia 运行层。
**不修改 Folia 应用源码**：全部通过外挂启动脚本、输入守护、EGL shim 与更新助手实现，所以可以直接跟随上游发版（`update.py` 下载官方 arm64 包替换 `app/`）。

完整实测记录（安装包、性能数据、黑屏根因、每一步验证）见 [docs/Folia-掌机移植说明.md](docs/Folia-掌机移植说明.md)。

## 特性

- **纯手柄操作**：`folia-inputd` 读 evdev（ANBERNIC-keys），经 XTest 注入鼠标/滚轮/按键；
- **显示**：Xorg fbdev（ShadowFB，720×480×24）+ Electron `--ozone-platform=x11 --force-device-scale-factor=0.6`；
- **Mali-G31 GPU**：`eglshim` 把系统 fbdev winsys 的 libmali 适配成 ANGLE 需要的 EGL（EGL 1.4），Chromium 以 ANGLE `gl-egl` 拿到 WebGL2；
- **音频**：PipeWire + pipewire-pulse（PulseAudio 兼容）→ ALSA；Chromium 正常出声；
- **自动更新**：`update.py` 在应用运行后台查 GitHub 最新 arm64 包，退出时替换 `app/`（上游 Linux 包只检查不自动装）；
- **安全退出**：Start+Select 写退出文件，launcher 清理并交还 muOS 前端；
- **保持上游功能**：在线音源（QQ 音乐、酷狗内置；网易云可装社区音源模组 `folium-netease`）、AMLL 歌词、歌词动画、本地曲库。

## 目录

| 文件 | 作用 |
| --- | --- |
| `Folia.sh` | 卡2 入口脚本（放到 /mnt/sdcard/Roms/APPS/，前端 APPS 显示 Folia） |
| `launcher.sh` | 主启动器：检测是否由 muOS 前端启动 → Xorg fbdev → PipeWire → inputd → Mali shim → Electron → 退出清理 |
| `xorg-fb.conf` | Xorg fbdev 720×480 24bit 配置 |
| `update.py` | 自动更新助手：`check` 后台下载校验；`apply` 退出时替换 app |
| `src/folia-inputd.c` / `bin/folia-inputd` | 手柄→XTest 输入守护（源码 + aarch64 预编译） |
| `src/eglshim.c` / `bin/eglshim.so` | Mali EGL shim（编译为 /opt/folia-mali/libEGL.so.1） |
| `src/fbtool.c` / `bin/fbtool` | 保存/还原 fb0 var（Xorg fbdev 改动前） |
| `icon/Folia.png` | 256×256 图标（放 `APPS/imgs/Folia.png`） |
| `docs/Folia-掌机移植说明.md` | 完整实测文档 |
| `docs/media-session.conf.example` | 修改后的 /etc/pipewire/media-session.d/media-session.conf |
| `install.sh` | 一键安装运行层到卡2（`sudo bash install.sh`） |

## 安装（卡2 `/mnt/sdcard/Roms/APPS`）

### 1. 系统依赖（H700 / Ubuntu 22.04 jammy / arm64，只需一次）

```bash
cat >/tmp/ports.list <<'EOF'
deb http://ports.ubuntu.com/ubuntu-ports jammy main universe
deb http://ports.ubuntu.com/ubuntu-ports jammy-updates main universe
EOF
apt-get update -o Dir::Etc::sourcelist=/tmp/ports.list -o Dir::Etc::sourceparts=/dev/null
apt-get install -y -o Dir::Etc::sourcelist=/tmp/ports.list -o Dir::Etc::sourceparts=/dev/null \
  xserver-xorg-core xserver-xorg-video-fbdev xserver-xorg-input-libinput xserver-xorg-input-evdev \
  pipewire pipewire-pulse pipewire-media-session pulseaudio-utils net-tools xdotool
```

把 `docs/media-session.conf.example` 拷到 `/etc/pipewire/media-session.d/media-session.conf`
（默认模块组里加入 metadata/default-nodes/default-profile/default-routes/alsa-seq/alsa-monitor，否则只有 auto_null sink）。

### 2. 官方 Folia arm64 包

从 [folia-major releases](https://github.com/chthollyphile/folia-major/releases) 下载 `folia-major-<版本>-linux-arm64.tar.gz`，
用 `install.sh` 解压到 `/mnt/sdcard/Roms/APPS/folia/app/`（tar 根目录带一层 `folia-major-<版本>-linux-arm64/`，用 `--strip-components=1`），并把版本号写进 `folia/version`。

### 3. 本仓库文件

```bash
# 在掌机上（或把仓库目录拷到掌机后）：
FOLIA_TGZ=/path/to/folia-major-0.8.6-linux-arm64.tar.gz sudo bash pocket/install.sh
```

`install.sh` 会把运行层拷到 `/mnt/sdcard/Roms/APPS/folia/`、入口 `Folia.sh` 与图标 `imgs/Folia.png`。
之后在 muOS 的 **APPS** 菜单里就会出现 Folia。

> 更新提醒：`update.py` 只替换 `app/`，`home/`（配置、模组、信任记录）与运行层脚本保持不变。

## 手柄映射（H700 ANBERNIC-keys 物理键码，evdev）

| 输入 | 动作 |
| --- | --- |
| 左摇杆（ABS_Z/ABS_RX）、右摇杆（ABS_RY/ABS_RZ）、十字键（HAT0X/HAT0Y） | 移动鼠标指针（死区 14%，摇杆 520px/s，十字键 280px/s） |
| A(304)、L1(308)、R1(309)、L3(313)、R3(316) | 鼠标左键 |
| B(305)、L2(314)、R2(315) | 鼠标右键 |
| Y(306) | 滚轮下一位（button 5） |
| X(307) | 滚轮上一位（button 4） |
| Start(311) 短按 | 黑屏（全屏黑窗，吞掉输入）/ 再按唤醒 |
| Start + Select(310) | 退出 Folia，回到 muOS 前端 |
| 音量键（KEY_VOLUMEUP 115 / KEY_VOLUMEDOWN 114，event1/event2） | 调 PipeWire 默认 sink 音量 ±5%（`pactl set-sink-volume @DEFAULT_SINK@ ±5%`，失败回退 ALSA `digital volume` 4±） |
| 静音键（KEY_MUTE 113，event0 / event2） | 切换默认 sink 静音（`pactl set-sink-mute @DEFAULT_SINK@ toggle`，回退 `amixer -c 0 sset 'SPK' toggle`） |

## 首次启动后建议的应用设置（已在本机验证）

设置 → 动画与性能：

- 歌词画布分辨率 **0.5×**、抗锯齿 **关**；
- **静态模式 关**（开了会冻结所有歌词动画）；
- 关闭主页动态背景；
- 界面缩放 125%（`localStorage: ui_zoom_enabled=true, ui_zoom_step=125`）——配合 `--force-device-scale-factor=0.6` 在 720×480 上清晰可读；
- 歌词样式选 **tune** 或 **still**：H700 无 GPU / Mali 下只有这两个流畅（tune 实测 17.6fps @Mali，still 约 58fps；classic / monet / partita 等重样式 5–7fps）；
- 播放进入视图：**player**（点播放直接进歌词播放页）。

## 从源码构建（设备上有 gcc）

```bash
gcc -O2 -o folia-inputd src/folia-inputd.c -lX11 -lXtst -lm
gcc -O2 -o fbtool src/fbtool.c
gcc -shared -fPIC -O2 -o eglshim.so src/eglshim.c -ldl
```

`bin/*` 是 aarch64（H700）预编译产物，可执行文件放 `folia/bin/`，`eglshim.so` 会被 launcher 拷成 `/opt/folia-mali/libEGL.so.1`。

## 已知限制（实测）

- **本地「导入文件夹」**：Electron 43 Linux 的 `showDirectoryPicker()` 在本机（有/无 xdg-desktop-portal 均如此）返回 AbortError，暂不可用（上游问题）；
- **无 keyring**：日志 `No OS credential encryption available; online accounts will not persist`，在线账号登录态可能不持久；网易云/QQ 扫码登录需用户自行在应用内完成；
- **HiFi 播放**：系统 mpv 0.35 低于 Folia 要求的 0.39，HiFi 不可用；普通 Chromium 播放正常；
- **无 GPU 回退**：`FOLIA_LINUX_GRAPHICS_MODE=software` 时不加载 Mali shim（纯软件渲染，WebGL 样式如 diorama 会崩、黑屏）；
- **黑屏**：不要用 `systemctl stop/start launcher` 或 `kill -9 muos2.bin` 切换前端（会让 muos2 卡在 tty3 等 VT 切换而黑屏）；请始终从 muOS 菜单进出，黑屏时 `reboot` 即可恢复。细节与根因见 `docs/Folia-掌机移植说明.md`；
- 屏幕 720×480，没有窗口管理器（override-redirect 黑窗实现熄屏）。

## 许可证

本目录的脚本与代码随 Folia 主仓库（AGPL-3.0）一同发布。
