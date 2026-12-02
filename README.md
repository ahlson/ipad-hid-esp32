# ESP32-S3 iPad HID Controller

> 项目仓库：https://github.com/ahlson/ipad-hid-esp32

用 ESP32-S3 N16R8 把 Windows 变成 iPad 的"无线键鼠"：Windows 通过局域网 TCP 发命令，ESP32 通过 USB-OTG 口把命令转成标准 USB HID（鼠标 + 键盘）控制 iPad。配套一个本地 Web 可视化控制面板，支持全屏、鼠标移动、手指滑动、点击、打字。

```
Windows 浏览器 / Python 客户端
        │  Wi-Fi (TCP 8888, 仅局域网)
        ▼
ESP32-S3 N16R8 ──USB-OTG(GPIO19/20)──► iPad Air 5
```

**背景与实测**：本项目在 Windows 11 + ESP-IDF 5.5.5 + ESP32-S3 DevKitC-1 兼容板（16 MB Flash / 8 MB PSRAM）+ iPad Air 5 上完整验证：iPadOS 将设备识别为标准 USB HID 鼠标 + 键盘，无需越狱、无需安装 App。

---

## 目录

1. [硬件清单与接线](#1-硬件清单与接线)
2. [安装 ESP-IDF](#2-安装-esp-idf)
3. [配置 Wi-Fi（重要：不要提交密码）](#3-配置-wifi)
4. [编译固件](#4-编译固件)
5. [烧录固件（从零详细步骤）](#5-烧录固件从零详细步骤)
6. [验证：确认 HID 生效](#6-验证确认-hid-生效)
7. [使用 Web 可视化控制面板](#7-使用-web-可视化控制面板)
8. [命令协议参考](#8-命令协议参考)
9. [让 AI 控制 iPad（屏幕感知方案）](#9-让-ai-控制-ipad屏幕感知方案)
10. [常见问题排查](#10-常见问题排查)
11. [安全说明](#11-安全说明)
12. [源码结构](#12-源码结构)

---

## 1. 硬件清单与接线

- ESP32-S3 N16R8 开发板（16 MB Flash + 8 MB PSRAM，带两个 USB-C 口）
- iPad Air 5（USB-C 口）
- Windows 11 电脑
- 2.4 GHz Wi-Fi（ESP32-S3 **仅支持 2.4 GHz**，不支持 5 GHz）

**两个 USB 口的分工**（以常见 DevKitC-1 兼容板为例，务必看你自己板子的丝印）：

| 接口 | 丝印 | 芯片 | 用途 |
| --- | --- | --- | --- |
| 下方 | `COM` | CH343 等 USB-UART | **烧录 / 日志**（接电脑） |
| 上方 | `USB-OTG` | ESP32 原生 USB (GPIO19 D-, GPIO20 D+) | **HID 控制 iPad** |

> 不同厂商板子丝印可能不同。判断方法：接电脑后能枚举出 COM 口的是 UART 口；枚举出 `VID_303A` 且描述含 `USB` / `JTAG` / `RNDIS` 的是原生 USB OTG 口。

**接线**
- 烧录时：下方 `COM` 口 → 电脑 USB。
- 使用时：上方 `USB-OTG` 口 → iPad USB-C（ESP32 由 iPad 供电）。
- iPad 需解锁；首次连接若弹出"信任此设备"请选择信任。

---

## 2. 安装 ESP-IDF

1. 下载官方安装管理器 EIM：https://dl.espressif.com/dl/eim/
2. 参考官方文档：https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/windows-setup.html
3. 安装时选择：
   - 稳定版 ESP-IDF（本项目用 **v5.5.5**，勿用 nightly）
   - 目标芯片勾选 ESP32-S3
   - 勾选 Python、CMake、Ninja、OpenOCD 工具链
4. 安装完成后，打开"ESP-IDF PowerShell"并执行：

```powershell
idf.py --version
```

应输出 `ESP-IDF v5.x.x`。若 PowerShell 执行策略阻止激活脚本，可用单进程绕过（不改系统策略）：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "idf.py --version"
```

---

## 3. 配置 Wi-Fi

> **安全提醒**：`sdkconfig.defaults` 中已放入占位符。请只在你本机填写真实凭据，**不要把含密码的文件提交到 GitHub**。

编辑 `sdkconfig.defaults`：

```
CONFIG_IPAD_WIFI_SSID="你的2.4G WiFi名称"
CONFIG_IPAD_WIFI_PASSWORD="你的密码"
```

注意：SSID 名称里带 "5G" 不代表是 5 GHz 网络；ESP32-S3 只连 2.4 GHz，请确保该网络实际为 2.4 GHz。

---

## 4. 编译固件

在"ESP-IDF PowerShell"中进入项目目录：

```powershell
cd C:\路径\ipad-hid-esp32
idf.py set-target esp32s3
idf.py build
```

成功标志：`Project build complete`，固件位于 `build\ipad_hid_esp32.bin`。

首次 build 会从组件仓库拉取 `espressif/esp_tinyusb`（本项目用 3.0.1），需联网。

---

## 5. 烧录固件（从零详细步骤）

**第 1 步：接线**
用 USB 线把 ESP32 的**下方 COM 口**接到电脑。确保 iPad 未连接（烧录时不要接 iPad）。

**第 2 步：确认 COM 端口**
在 PowerShell 中：

```powershell
[System.IO.Ports.SerialPort]::GetPortNames()
```

记下端口号，例如 `COM4`。若设备管理器里出现 "USB-Enhanced-SERIAL CH343 (COM4)" 即正确。

**第 3 步：（可选）只读确认芯片**
```powershell
idf.py -p COM4 monitor    # 或先用 esptool 读取信息
python -m esptool --chip esp32s3 -p COM4 flash_id
```
应显示 `Detected flash size: 16MB`。

**第 4 步：烧录**
在 ESP-IDF PowerShell 中：

```powershell
idf.py -p COM4 flash
```

典型输出：

```
Writing at 0x00010000... (100 %)
Wrote xxxxxx bytes
Hash of data verified.
Hard resetting via RTS pin...
Done
```

看到 `Done` 且无 `error` 即成功。

**第 5 步：查看启动日志（确认 Wi-Fi 与 IP）**

```powershell
idf.py -p COM4 monitor
```

按 ESP32 复位键，观察日志：

```
wifi_sta: got IP: 192.168.x.x
tcp_server: TCP server listening on port 8888
```

记下 IP（例如 `192.168.2.230`），后面要用。**按 `Ctrl+]` 退出 monitor。**

> 烧录会覆盖开发板原有固件。本项目不会修改 eFuse、不会擦除 Flash 数据区。

---

## 6. 验证：确认 HID 生效

1. 拔掉 COM 口的线。
2. 把上方 `USB-OTG` 口接到 iPad。
3. iPad 点亮屏幕，等待出现鼠标指针（iPadOS 13.4+ 支持 USB HID 鼠标）。
4. 在 Windows 上用 Python 客户端测试（把 IP 换成你的实际 IP）：

```powershell
C:\Espressif\tools\python\v5.5.5\venv\Scripts\python.exe tools\tcp_client.py 192.168.2.230 PING
```
应返回 `PONG`。再试：

```
... tcp_client.py 192.168.2.230 "MOVE 100 50"     # iPad 指针应移动
... tcp_client.py 192.168.2.230 "CLICK left 1"    # 应点击
... tcp_client.py 192.168.2.230 "TYPE hello"      # 在输入框中应出现文字
```

---

## 7. 使用 Web 可视化控制面板

**本地模式（推荐先用）**

双击 `web\start_controller.bat`，它会启动本地转发服务器并打开浏览器 `http://127.0.0.1:8765/`。保持黑色控制台窗口打开。

> 为什么需要本地服务器？浏览器不能直连 TCP，也（在 http 下）不能跨域访问局域网设备。`server.py` 把浏览器的 HTTP 请求转发到 ESP32 的 TCP 端口，是本方案的关键桥梁。

**面板功能**
- 右上角：`GitHub` 按钮（源码与教程）、`全屏` 按钮。
- 顶部：可修改 ESP32 地址/端口，`测试 PING`。
- 触控板：
  - 移动鼠标 = 相对移动指针（灵敏度可调）
  - 轻点 = 单击
  - **按住拖动 = 手指滑动屏幕**（滚轮滚动，不会选中元素）← 默认"滑动模式"
  - 点"模式"按钮切到"拖拽模式"后，按住拖动 = 按下左键拖动
  - 滚轮 = 滚动
- 键盘区：打字发送、Enter/Tab/Esc/退格/删除/空格、⌘C/⌘V/⌘A、方向键、上下滚动。

**部署到 Cloudflare Pages（公网访问）**

静态页面在 `web/index.html`。但请注意：

> 部署到 Cloudflare 后，浏览器在公网，**无法直接访问你家里的 ESP32 局域网 IP**。要真正远程控制，需要二选一：
> 1. 用 **Cloudflare Tunnel** 把本地 `server.py`（8765）暴露到公网，页面同源访问 `/cmd`；
> 2. 或让页面填写一个公网可达的桥接服务地址（自建中继）。
>
> 单纯把静态页放到 Cloudflare，只能看到界面，不能控制设备。本项目默认按"同源 `/cmd`"设计，配合 Tunnel 使用即可正常工作。

---

## 8. 命令协议参考

TCP 端口 `8888`（仅局域网）。每行一条命令，换行结束。成功返回 `OK\n`。

| 命令 | 示例 | 说明 |
| --- | --- | --- |
| `PING` | `PING` | 返回 `PONG` |
| `STATUS` | `STATUS` | 返回 `OK HID device ready` |
| `MOVE dx dy` | `MOVE 20 -10` | 相对移动鼠标 |
| `CLICK [left\|right\|middle] [count]` | `CLICK left 2` | 单击/双击/右键 |
| `DOWN [button]` / `UP` | `DOWN left` | 按下/释放（配合 MOVE 拖拽） |
| `DRAG dx dy [steps] [button]` | `DRAG 100 0 10` | 分步拖动 |
| `WHEEL dy` | `WHEEL 4` | 滚轮/手指滑动，`+` 向下、`-` 向上 |
| `TYPE text` | `TYPE hello` | ASCII 文本输入 |
| `KEY combo` | `KEY GUI+C` | 组合键，Modifier：CTRL/SHIFT/ALT/GUI |

> iPadOS 的组合键用 GUI(⌘)，不是 Windows 的 Ctrl。

---

## 9. 让 AI 控制 iPad（屏幕感知方案）

本项目已完成"执行链路"（AI 可以发命令）。要让 AI **根据屏幕内容自动操作**，还缺"感知链路"——AI 需要看到 iPad 屏幕。

**关键约束**：iPad Air 5 只有一个 USB-C 口，已被 ESP32 占用做 HID，因此 **USB 有线投屏不可用**，只能走 AirPlay 无线投屏（不影响 ESP32）。

三种方案：

| 方案 | 做法 | 优点 | 缺点 |
| --- | --- | --- | --- |
| A. AirPlay 接收软件 | Windows 装 5KPlayer / Mochi Mirror / AirServer，iPad 屏幕镜像到 Windows，AI 截图识别 | 零硬件、配置快 | 有延迟、依赖 Wi-Fi 质量 |
| B. 对话式（最易起步） | 投屏后把截图发给 AI，AI 看图后调用本项目的 TCP 命令操作 | 立即可用、零 API 成本 | 需人在环触发 |
| C. 全自动 Agent | 脚本循环：截图 → 视觉大模型 → 生成命令 → 发 TCP | 全自动 | 需大模型 API Key、有费用 |

对接点：AI 只要会发 HTTP（本地 `server.py` 的 `/cmd`）或直接发 TCP（8888），就能控制 iPad。参考 `tools/tcp_client.py`。

---

## 10. 常见问题排查

| 现象 | 可能原因 | 解决 |
| --- | --- | --- |
| `idf.py` 找不到 | 未激活 ESP-IDF 环境 | 用"ESP-IDF PowerShell"或执行导出脚本 |
| 编译报错 `HID_MOD_*` 未定义 | TinyUSB 版本差异 | 本项目已适配 v3（`KEYBOARD_MODIFIER_*`） |
| 烧录找不到端口 | 驱动未装/线接错 | 确认接 COM 口、装 CH343/CP210x 驱动 |
| 指针不动 | 接错口/屏幕未亮 | 必须接 `USB-OTG` 口；点亮 iPad 屏幕 |
| 点击不生效 | iPad 未信任设备 | iPad 上点"信任此设备" |
| Web 页面显示离线 | server.py 未运行 | 双击 `start_controller.bat`，保持控制台打开 |
| 公网页面无法控制 | 浏览器访问不到局域网 IP | 用 Cloudflare Tunnel 暴露本地 server.py |

---

## 11. 安全说明

- 仅监听局域网 TCP 8888，**不开放公网端口**。
- Web 服务器只绑定 `127.0.0.1`，并屏蔽 `ERASE` / `EFUSE` / `REBOOT` 等危险命令。
- 不修改 eFuse、不擦除 Flash 数据区、不修改 GPIO19/20 配置。
- **切勿把真实 Wi-Fi 密码提交到公开仓库**；`sdkconfig.defaults` 中请使用占位符，本地编译时再填写（可将真实值放入 `.gitignore` 的 `sdkconfig` 中）。

---

## 12. 源码结构

```
ipad-hid-esp32/
├── CMakeLists.txt              # 顶层工程（已移除 MINIMAL_BUILD 以保留组件扩展）
├── sdkconfig.defaults          # 目标芯片/Flash/PSRAM/USB HID 配置（密码为占位符）
├── main/
│   ├── main.c                  # 初始化入口
│   ├── hid_device.c/.h         # HID 报告队列、鼠标/键盘/滚轮发送、ASCII 映射
│   ├── usb_descriptors.c/.h    # 复合 HID 描述符（键盘 Report ID 1 + 鼠标 2）
│   ├── wifi_sta.c/.h           # Wi-Fi STA 连接与重连
│   ├── tcp_server.c/.h         # 局域网 TCP 命令服务与解析
│   ├── Kconfig.projbuild       # Wi-Fi 凭据/端口配置菜单
│   └── idf_component.yml       # esp_tinyusb 依赖
└── web/
    ├── index.html              # H5 控制面板（全屏/滑动/点击/键盘/日志）
    ├── server.py               # 本地 HTTP→TCP 转发服务器（零第三方依赖）
    └── start_controller.bat    # 一键启动脚本
```

**许可证**：MIT（可在此处添加 LICENSE 文件）。

**致谢**：Espressif ESP-IDF 与 TinyUSB 项目。
