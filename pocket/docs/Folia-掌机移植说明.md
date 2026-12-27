# Folia 掌机移植说明（RG34XX-SP / H700 实测）

## 安装位置与启动
- 卡2：`/mnt/sdcard/Roms/APPS/Folia.sh`（前端「APPS」中显示 Folia）；`Folia.sh` 调用 `/mnt/sdcard/Roms/APPS/folia/launcher.sh`。
- 图标：`/mnt/sdcard/Roms/APPS/imgs/Folia.png`（256×256 PNG，取自官方 `app/resources/icon.png` 512×512 缩放；与 `网易云音乐.png`、`ROCreader.png` 同规则：文件名 = 入口脚本名）；本地备份 `device_backups/Folia.png`。
- 应用本体：`/mnt/sdcard/Roms/APPS/folia/app/`（官方 v0.8.6 linux-arm64 包解压，未改二进制；2026-12-27 从 0.8.4 升级）。
- 配置与数据：`/mnt/sdcard/Roms/APPS/folia/home/`；日志：`/mnt/sdcard/Roms/APPS/folia/folia-launch.log`、`update.log`、`xorg.log`。
- 本地备份：`E:\document\folia\device_backups\`（launcher.sh、update.py、xorg-fb.conf、version、media-session.conf、folia-inputd 及源码、eglshim 源码与 .so、fbtool、Folia.sh、Folia.png）。

## 运行时栈（launcher.sh）
1. 检测自己是否在 `launcher.service` cgroup 内：
   - 在（从 muOS 菜单点 Folia，或从 SSH 启动时自动交接）：等 muos2 退出后直接继续，退出时也不重启 launcher，由 `loadapp.sh → dmenu_ln` 循环自行重启 muos2；
   - 不在且有 muos2 在跑（SSH 手动启动）：写 `/tmp/.next` 后给 muos2 发 SIGTERM（正常退出），由 dmenu_ln 接棒执行 `Folia.sh`，本进程直接退出；
   - 不在且没有 muos2：走 systemctl stop launcher 的老路径（仅兜底，见下「黑屏」一节）。
2. 保存 fb0 var（`bin/fbtool save`），启动 Xorg `:1`（fbdev + ShadowFB，720x480x24，配置 `xorg-fb.conf`）；退出时 `bin/fbtool restore` 还原；
3. 启动 PipeWire + pipewire-media-session + pipewire-pulse（PulseAudio 兼容），默认 sink 设为 `alsa_output.platform-soc_03000000_codec_mach.stereo-fallback`；
4. 启动 `bin/folia-inputd`（/dev/input/event1 → XTest）；
5. 准备 Mali EGL shim（见下「Mali-G31 GPU 加速」），以 `FOLIA_LINUX_GRAPHICS_MODE=system` 启动 `app/folia-major --no-sandbox --ozone-platform=x11 --force-device-scale-factor=0.6 --disable-features=WaylandWindowDecorations --use-gl=angle --use-angle=gl-egl --ignore-gpu-blocklist`（无 shim 或设 `software` 时不带最后三个参数）；
6. 后台运行 `update.py check`；退出时 `update.py apply` 并恢复 muOS 前端。

## 手柄映射（folia-inputd，物理键码）
- 左摇杆 ABS_Z(2)/ABS_RX(3) → 鼠标 X/Y；右摇杆 ABS_RY(4)/ABS_RZ(5) → 鼠标 X/Y；十字键 ABS_HAT0X(16)/ABS_HAT0Y(17) → 鼠标 X/Y；死区 14%，摇杆最大 520px/s，十字键 280px/s。
- 鼠标左键：A(304)、L1(308)、R1(309)、L3(313)、R3(316)；
- 鼠标右键：B(305)、L2(314)、R2(315)；
- 滚轮下一位：Y(306)（button 5）；滚轮上一位：X(307)（button 4）；
- Start(311) 短按（<550ms）：显示全屏 override-redirect 黑窗（每 800ms 置顶），再按恢复；黑屏期间吞掉输入；
- Start+Select(311+310)：写 `/tmp/folia-pad/quit`，launcher 退出应用并恢复前端。
- 已用 FIFO 注入 evdev 逐项验证（摇杆、十字键、全部按键、滚轮方向、Start 黑屏/唤醒、Start+Select 退出）。

## 性能与显示调优（已写入应用配置 localStorage）
- 默认图形模式 `system` + Mali shim（见下节）；`static_mode=false`（动画打开，之前为了卡顿设成 true 导致「歌词样式都是静止的」）；`visualizer_mode=tune`；`disable_home_dynamic_background=true`；
- `lyric_render_quality={"scale":0.5,"antialias":"off"}`；界面缩放 `ui_zoom_enabled=true`、`ui_zoom_step=125`（CSS 960x640，DPR 0.75），文字更易读；
- 帧率（播放 24s 本地 WAV+LRC，动画开）：无 GPU 时 tune 5.0fps、monet/classic/partita 6.8–7.2fps、still 57.8fps、tune（static_mode=true 无动画）56.8fps；Mali 启用后 tune 17.6fps、diorama 5fps（可正常显示，不再黑屏）、still ~58fps；
- 结论：H700 上 3D/重特效样式仍偏慢；日常推荐 `tune`/`still`。`playback_entry_view=player`（点播放直接进歌词播放页，而不是队列拼贴）。

## Mali-G31 GPU 加速（2026-12-26 打通）
- 硬件：`/dev/mali0` + `mali_kbase` 内核驱动（无 DRM、无 /dev/dri）；系统自带 `/lib/libmali.so.0.20.0`（fbdev winsys）与 `/lib/libEGL.so.1.4.0` / `libGLESv2.so.2.1.0` 包装库。包装库的问题：会把 X11 的 Display 指针传给 fbdev winsys，`eglGetDisplay` 失败；且不导出 ANGLE 需要的 `eglGetPlatformDisplayEXT`。
- 解决：`/opt/folia-mali/libEGL.so.1` 是自写的 EGL shim（源码 `bin/eglshim.c`、同文件另存 `bin/eglshim.so`）：转发到系统 libmali；`eglGetDisplay` 一律改用 `EGL_DEFAULT_DISPLAY`；`eglGetPlatformDisplay*` 返回它；`eglGetProcAddress` 优先返回 shim 自身符号（这样 ANGLE 经由 shim 调 `eglGetDisplay`），其余转发 mali。shim 定位自身用 `dladdr((void*)eglGetDisplay)` 的 `dli_fname` 再 `dlopen`（原先写死 `/tmp/mali_egl/libEGL.so.1`，该临时目录删掉后 shim 失效、ANGLE 报 `Failed to get system egl display` / `EGL_NOT_INITIALIZED`、GPU 进程退出、WebGL 再次不可用——2026-12-26 已修复并重编：`bin/eglshim.so` 与 `/opt/folia-mali/libEGL.so.1` 同为 23648 字节，md5 138fa9a0b7ecdcb90236709f2caaf3aa）。`launcher.sh` 在 `/opt/folia-mali` 缺失时会从 `bin/eglshim.so` 自动重建（含指向 `/lib/libmali.so.0.20.0`、`/lib/libGLESv2.so.2.1.0` 的符号链接）。
- 启动：`FOLIA_LINUX_GRAPHICS_MODE=system` + `LD_LIBRARY_PATH=/opt/folia-mali` + `--use-gl=angle --use-angle=gl-egl --ignore-gpu-blocklist`。系统自带的 `/lib/aarch64-linux-gnu/libEGL.so.1`、`libGLESv2.so.2` 已还原为 Mesa（不依赖全局替换；之前实验期的临时替换已还原）。
- 效果（Chromium SystemInfo）：`webgl=enabled_readback`，设备 `ANGLE (ARM, Mali-G31, OpenGL ES 3.2 v1.r20p0-01rel0…)`；但 `gpu_compositing=disabled_software`（Mali fbdev EGL 不能给 X11 窗口建 surface，Chromium 回退软件合成；日志里的 `No suitable EGL configs found for initialization` 非致命）。
- 帧率变化：tune（动画开）5.0 → 17.6fps；diorama 之前因无 WebGL 整页黑屏崩溃，现在**可正常显示**（约 5fps）；空载 CPU ~12%。
- 回退：`FOLIA_LINUX_GRAPHICS_MODE=software`（launcher 不附加 GL 参数，纯软件模式，但 WebGL 样式会崩）。

## 网易云音乐音源模组（2026-12-26 安装并启用）
- 模组：`folium-netease` v1.0.0（网易云音乐，社区/未签名，来源 folium 市场 awesome 列表，仓库 irtrdr/folium-netease，声明音源 `netease`，要求 Folia >= 0.8.2）。
- 安装位置：`/mnt/sdcard/Roms/APPS/folia/home/.config/Folia/mods/folium-netease/`（51MB：mod.json、client.mjs、index.cjs、worker.cjs、deps.*.asar、locales、README）。
- 启用（审批）：设置 → 音源 里点网易云的启用（或 `window.electron.mods.setModEnabled("folium-netease", true)`）会弹原生「启用模组」确认框（第三方代码警告 + 内容指纹 304e926c8daf），点「仍要启用」写入信任记录 `mod-system.json` 的 `mods.enabled.folium-netease = {enabled:true, digest:"sha256:304e926c8dafee325b57dcee3c3f4bdf2ab99a30c9d7a34759bf0c68276a8f37", confirmedAt:"2026-12-26T08:10:46.816Z"}`；模组文件变化后指纹失效需重新确认。
- 状态：`listMods` → status=loaded、enabled=true、mainState=ready、sig=unsigned；`getSourceStates` → netease enabled、tier=user、takeover=true；重启后日志有 `[Netease API] startup running`（本地 worker 端口 37485）说明持久生效。
- 实测：搜索「晴天 周杰伦」在「网易云」标签下返回 251 条结果；点第一首「晴天 (原唱 周杰伦)」可播放（audio src = https://m701.music.126.net/...，/proc/asound/card0/pcm0p/sub0/status=RUNNING），同时 AMLL Proxy 去 api.amll.dev 拉歌词 200；未登录即可搜索并播放可用曲目。
- 登录：设置 → 音源 的网易云显示「未登录」，在应用内点登录会出二维码，需要用户自己用网易云 App 扫码（且本机无 keyring，登录态可能无法持久化）。
- 卸载/停用：设置 → 音源 停用，或设置 → 模组 里移除（移除会同时删掉该模组的数据）；更新应用（update.py）只替换 `app/`，`home/` 下的模组与信任记录保留。
## 已装系统包（通过 /tmp/ports.list → ports.ubuntu.com jammy，apt 装在根分区 /usr）
- Xorg：xserver-xorg-core 21.1.4、xserver-xorg-video-fbdev、xserver-xorg-input-libinput、xserver-xorg-input-evdev、xdotool；
- 音频：pipewire 0.3.48、pipewire-pulse、pipewire-media-session、pulseaudio-utils、net-tools，libpulse0 等；
- 其它：xdg-desktop-portal、xdg-desktop-portal-gtk（用于尝试本地文件夹选择，仍未解决）、matchbox-window-manager（已安装但最终未使用）。
- 系统级改动：`/etc/pipewire/media-session.d/media-session.conf` 的 `default` 模块组追加 `metadata/default-nodes/default-profile/default-routes/alsa-seq/alsa-monitor`（原文件备份见 device_backups/media-session.conf 为修改后版本）。

## 自动更新（update.py）
- Folia 官方 Linux tar.gz 不支持自动更新（`isAutoUpdaterSupported()` 仅 win32）；
- `update.py check`：GET api.github.com latest release → 与 `version` 比较 → 有新版则按镜像列表（edgeone.gh-proxy.com / ghproxy.net / gh-proxy.com / github.moeyy.xyz / 原址）下载 `*linux-arm64.tar.gz` 到 `update/`，校验 size 与 sha256 digest（若资产提供）并解压，写 `update/ready` 与 `update/version`；
- `update.py apply`：在 launcher cleanup 中执行（应用已退出），`app` → `app.old`、新目录 → `app`、更新 `version`，后台清理旧目录与 stage；
- 实测 up to date（0.8.4、0.8.6）；下载/替换分支未能在无新版发布时端到端触发，但逻辑与镜像可达性已核对。
- 2026-12-27：0.8.6 发布后 `update.py check` 在掌机上发现 latest 0.8.6，但 edgeone 镜像下载超时（36MB 后无进展）；改为本机经 ghproxy.net/gh-proxy.com 分块下载（`tools/download086c.mjs`，148s，sha256 `885606168d6c163fba887f027bc86f315191be529bd4481440c3d190365a91e7` 校验通过），pscp 上传到 `update/folia.tar.gz`、掌机 `tar -xzf` 解压到 `update/extract`、核对 151 个文件大小一致后 `mv app app.old.084`→`mv extract/folia-major-0.8.6-linux-arm64 app`→`echo 0.8.6 > version`，验证后删除旧版与 stage。

## 黑屏问题：根因、处理与使用须知（2026-12-26 定位）
- **现象**：点 Folia 后或退出 Folia 后掌机黑屏（屏幕全黑，无画面）。
- **根因（实测复现）**：muOS 前端 `muos2.bin` 被**非正常终止**（`systemctl stop launcher` 只会 killall loadapp.sh / 给 dmenu.bin 发信号，不会正常关 muos2；再配合 `kill -9` 强杀）后，它占用的 VT2 没有释放；`loadapp.sh → dmenu_ln` 重启的新 `muos2.bin` 通过 `VT_OPENQRY` 拿到 `tty3`，卡在 `__vt_event_wait`（等待 VT 切换，本机 `chvt 3` 也会挂起），VmRSS 仅 2MB、线程 2 → muOS 界面永远起不来 = 黑屏。此现象与 Xorg / fbdev 无关（不跑 Xorg 只做 stop/start launcher 也能复现）。
- **正确流程（已验证）**：只通过 muOS 自己的切换机制：用户从菜单选 Folia → muos2 正常退出（exit 0）→ `dmenu_ln` 执行 `/tmp/.next` → `Folia.sh` → `launcher.sh`（`in_frontend_cgroup=1`，不再碰 systemctl）→ 使用中…… → 退出（Start+Select 或应用内退出）→ `launcher.sh` cleanup 只清理自己的 Xorg/PipeWire/inputd/folia，不重启 launcher → `sh /tmp/.next` 返回 → `loadapp.sh` 循环 → `dmenu_ln` → 新 `muos2.bin` 正常拿到 `tty2`（VmRSS ≈ 156MB、线程 6、wchan 0）。
- **退出后 muOS 前端恢复正常**已多次实测（probe262/267：新 muos2 pid 4485/5050，tty2，RSS 155784，threads 6）。
- **使用须知**：
  - 请从 muOS 菜单打开 Folia（APPS → Folia）；不要用 `systemctl stop/start launcher` 或 `kill -9 muos2.bin` 来切换；
  - 从 SSH 手动 `bash /mnt/sdcard/Roms/APPS/Folia.sh` 也可：脚本会自动写 `/tmp/.next` 并给 muos2 发 SIGTERM 交接，不会弄坏前端（probe266 验证）；
  - 一旦黑屏（无论何因）：`reboot` 即可恢复（已验证）；**不要**反复 systemctl restart。
  - `launcher.sh` 中 IN_FRONTEND=0 且无 muos2 的旧分支（systemctl stop/start）还在，只在既没 muos2 也不在 cgroup 的异常情况下才会走到。

## 已验证 / 已知限制
- 已验证：Folia 0.8.4 → 0.8.6 升级（app.asar package.json version=0.8.6；启动正常、Xorg/pipewire/inputd/Mali shim `eglInitialize -> 1`、网易云模组 `[Netease API] startup running`、截图正常、无 9222 端口）；Folia 从 muOS 菜单流程启动（含 SSH 自动交接）与退出后 muOS 前端恢复（muos2 tty2/156MB）、本地曲目播放（OPFS 测试导入 24s WAV + 同名 LRC，测试数据已清理）、歌词动画显示与帧率测量、Mali-G31 WebGL（`ANGLE (ARM, Mali-G31…)`）与 diorama 样式恢复、音频输出（PipeWire → ALSA，/proc/asound/card0/pcm0p/sub0/status=RUNNING）、手柄全键映射与 Start 行为、正常退出并恢复 muOS 前端、更新检查、无调试端口（9222 已关闭、LD_DEBUG 已去掉）。
- QQ 音乐在线搜索可用（20+ 结果）；未登录时播放提示「QQ音乐未返回音频」；登录弹窗显示二维码，扫码需用户自行完成；
- 网易云音乐音源模组（folium-netease v1.0.0，社区未签名）已安装并启用：搜索 251 条、未登录可播放可用曲目、重启后自动加载；登录需用户自行扫码。
- 本地「导入文件夹」：`window.showDirectoryPicker()` 在 Electron 43/Linux 无 portal 或 portal 存在时均 AbortError（Electron/Chromium portal 路径问题），暂不可用；如需导入本地音乐需上游修复或用其他入口；
- 账号凭据：`No OS credential encryption available; online accounts will not persist`（无 keyring/libsecret 服务），在线登录状态无法持久化；
- HiFi 播放：系统 mpv 0.35.0 低于 Folia 要求的 0.39.0，HiFi 不可用；普通 Chromium 播放可用；
- 启动日志有 `[KuGouSession] save-failed`（酷狗会话保存失败）；
- 屏幕：720x480 fbdev；Mali-G31 已通过 EGL shim + ANGLE 用于 WebGL，但 Chromium 合成仍是软件（`gpu_compositing=disabled_software`）；SwiftShader 模式不可用（1–7fps）；
- 首次启动有版本更新弹窗与「认识思索模式」/「认识 Folia」引导，需点击关闭。

## 发布包（2026-12-27 打包）
- 解包目录：`E:\document\folia\dist\Folia\` —— `Folia.sh`、`folia/`（launcher.sh、xorg-fb.conf、update.py、version=0.8.6、eglshim.c、bin/{folia-inputd,fbtool,eglshim.so}、app/ 为官方 0.8.6）、`imgs/Folia.png`、`使用说明.txt`；不含 `home/`（用户数据、模组）和日志，首次启动自建 home。
- 压缩包：`dist\Folia-0.8.6-pocket-H700.tar.gz`（295,157,040 B，sha256 `3e59c281a8076be571eccc058ef4a78fcce8013142f48eb786f81897af2a83c5`）与 `dist\Folia-0.8.6-pocket-H700.zip`（295,188,075 B，sha256 `0b60d67ed99de8fd9ed3f1c56e3697daff28c8cab6688ae06ebe291349c000fe`），各带 `.sha256` 文件；tar/zip 内保留可执行权限（Folia.sh、launcher.sh、bin/*、folia-major 0755）。
- 打包脚本：`tools/buildpack.py`（解压 0.8.6 tgz 到 dist/Folia/folia/app）、`tools/packtar.py`、`tools/packzip.py`；说明文本源 `tools/使用说明.txt`。

## 播放页封面显示排查（2026-12-27）
- 现象：封面墙（资料库墙面）封面正常，切到播放页后封面不显示。
- 排查方式：临时给 launcher 加 `--remote-debugging-port=9222` 用本机 CDP 调试（结束后已恢复干净 launcher，md5 `cfe9d4dac889874c2df4d402d36553ad`，重启验证无 9222）。
- 实测：网易云封面（p3.music.126.net）与 QQ 封面（y.gtimg.cn，应用会改 https）在页面内 `Image(crossOrigin='anonymous')` 都能正常加载；在播放页逐样式扫描 17 个可视化：`monet` 显示 304×304 专辑封面，`pendolo` 把封面画进 canvas，其余样式（tune/still/classic/partita/cadenza/cappella/claddagh/diorama/nebbia/fume/machi/metaphor/sonnet/tempera/tilt）本身不显示专辑封面（只有底部条 44px 隐藏缩略图），属样式设计。
- 另一诱因：QQ 音乐登录态过期时点歌返回「QQ音乐未返回音频 登录后或许可以播放」，播放页会空白（无歌词无封面）；重新扫码登录 QQ 后播放 渡口（蔡琴）封面正常。
- 结论：封面链路本身正常；「播放界面不显示封面」是部分歌词样式本身不显示封面，或 QQ 登录过期导致播放失败。QQ 登录态因无 keyring 重启后可能变为「QQ音乐的登录已过期」，需重新扫码。

## 音量键（2026-12-27 修复）
- 现象：播放中按音量键（KEY_VOLUMEUP/KEY_VOLUMEDOWN）无反应；Folia 声音走 PipeWire 默认 sink，muOS 前端的 ALSA 混音器（tinymixer）不会影响它。
- 原因：`folia-inputd` 原来只映射手柄按键/摇杆/滚轮，没有处理音量键；H700 上音量键在 event1（ANBERNIC-keys）与 event2（dierct-keys-polled），静音键在 event0（axp2202-pek）。
- 修复（`app/folia-inputd.c` → `bin/folia-inputd`，md5 `e021f3d3333725b00b5dfda7e3b73f5a`）：inputd 同时监听 `/dev/input/event0`、`event1`、`event2`，收到 114/115/113（value=1，同键 120 ms 去重）时 fork 执行：`pactl set-sink-volume @DEFAULT_SINK@ +5%` / `-5%`（失败回退 `amixer -c 0 sset 'digital volume' 4+/-`），静音用 `pactl set-sink-mute @DEFAULT_SINK@ toggle`（回退 `amixer -c 0 sset 'SPK' toggle`）；stderr 打印 `[inputd] volume key <code>` 到 `folia-launch.log`。
- 验证：用 `/dev/uinput` 造虚拟键盘（voltest）发 KEY_VOLUMEUP/DOWN，日志出现 `[inputd] volume key 115` / `114`，`pactl get-sink-volume` 74% → 79% → 74%；ALSA digital volume 保持 100%。
