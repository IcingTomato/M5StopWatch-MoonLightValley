# M5StopWatch · MoonLight Valley

运行在 **M5Stack StopWatch**（ESP32-S3 + 468×466 圆形 QSPI AMOLED）上的复古农场模拟游戏：支持四季场景、开荒耕种、畜牧养成、三层矿洞探险、鹈鹕镇 NPC 社交、真实时间/天气联动，以及 **Wi-Fi 直连 DeepSeek 自主游玩 + 本地网页对话干预台**。

> 本仓库仅包含固件源码与打包/调试工具，**不包含**任何个人 Wi-Fi/API 密钥或第三方美术素材文件。

---

## 核心特性

- **圆屏高帧率渲染（裸驱动 CO5300 QSPI @ 80 MHz）**
  - 468×466 圆形屏分条渲染 + PSRAM 半透明昼夜阴影缓存，无 LVGL 开销，支持流畅走动、天气粒子与淡入淡出场景过渡。
  - 环绕圆屏边缘的弧形工具栏与状态 HUD：左侧 5 槽工具栏（斧头 / 锄头 / 水壶 / 十字镐 / 镰刀），底部种子/出货篮栏，右侧体力条与矿洞血条。
- **完整农场循环与 4 张地图**
  - 开局为荒地农场（杂草 / 树枝 / 石头 / 高草），需按原版规则使用对应工具清理后再锄地、播种、浇水、收获与出货箱隔夜结算。
  - 支持 **4 种农场地图**（Standard / Riverland / Forest / Hill-top）、**4 季场景**（含四季有机圆弧土地边界与冬季柔化雪地）以及 **9 宫格自动连通耕地**。
  - 内置 5 项技能（Farming / Fishing / Foraging / Mining / Combat，Lv1–10 与 Lv5 职业分支）、出货品质星级、温室修复、定时加工机器（熔炉 / 蛋黄酱机 / 奶酪机 / 酒桶）、电视运势、稻草人防乌鸦等机制。
- **畜牧、钓鱼与三层矿洞**
  - 鸡舍与牧场：多品种小鸡、奶牛、鸭、兔、绵羊、山羊、猪、马，以及猫狗宠物；支持抱/摸互动冒爱心、拾蛋、干草喂养与好感度系统。
  - 钓鱼：真实抛竿 → 咬钩 → 绿条小游戏；**手动触屏全权操控，AI 调用 `CMD FISH` 时启用自动提竿与受等级/稀有度影响的 PD 控条，触屏可随时接管**。
  - 矿洞（1–120 层）：2× 洞口与 `MINE ↑` 岔路路牌引导，内分 **土层（1–39）/ 冰层（40–79）/ 熔岩层（80–120）**，支持洞内步行、挥镐挖矿爆火花、挥剑击退史莱姆、梯子下探与 5 层电梯存档。
- **鹈鹕镇与真实时间 / 天气联动**
  - 农场东侧石板路通往 `TOWN →`，走过路牌踩到出口边界即可通过淡入淡出过场进入四季鹈鹕镇，拜访 Pierre / Robin / Marnie / Mayor Lewis 并完成日常任务与赠礼。
  - 可选开启 **真实时间同步**（SNTP `CST-8`）与 **Open-Meteo 实时天气**（支持上海 / 北京 / 杭州 / 深圳 / 东京），同步日出/日落光照与雨雪粒子，并支持午休/夜猫子 `+1h` 节奏。
- **Wi-Fi 直连 DeepSeek AI + 本地网页对话控制台**
  - 固件内置追加式多轮对话上下文（PSRAM 存储，保持 DeepSeek 前缀缓存高命中率），走路/钓鱼/小憩期间自动跳过无效请求。
  - 支持通过 USB 串口与本地网页控制台（[ai_console.py](tools/ai_console.py)）实时查看 AI 思考流（`THINK` / `GOAL` / `CMD` / 缓存命中率）、**中文直接对话**、注入持久指令 `USER_HINT`、手动发送游戏指令以及查看内存上下文 `AI_CTX`。
- **人物捏脸、音频与存档迁移**
  - 开局支持性别、肤色、发型/发色、服装、宠物与自定义姓名；ES8311 合成音效；NVS 存档支持 V12/V13 → V14 自动无损迁移，体力上限 `2500`（星之果实可成长至 `2700`）。

---

## 目录结构

```text
.
├── CMakeLists.txt
├── partitions.csv            # 16MB Flash 自定义分区（保留 nvs @ 0x9000, factory @ 0x10000 4MB）
├── sdkconfig.defaults        # ESP32-S3, Octal PSRAM 80MHz, 240MHz, USB Serial/JTAG
├── assets/
│   ├── README.md             # 自定义 16x16 图集覆盖说明
│   └── local/.gitkeep        # 本地私有图集目录（gitignored）
├── main/
│   ├── main.cpp              # 入口、主循环、NVS 存档读写与 USB 串口协议
│   ├── co5300_raw.{h,cpp}    # CO5300 QSPI AMOLED 裸驱动、TE 同步与触控/按键输入
│   ├── farm_world.{h,cpp}    # 游戏世界、寻路、四季/室内/镇子/矿洞、钓鱼与 AI 指令执行
│   ├── ai_agent.{h,cpp}      # Wi-Fi STA、SNTP、Open-Meteo 天气与 DeepSeek 多轮代理
│   ├── audio_sfx.{h,cpp}     # ES8311 44.1kHz 合成音效
│   ├── hud_font.{h,cpp}      # 像素/星露谷位图字体与条带绘制
│   ├── sprites.{h,cpp}       # 无外部素材时的内置程序化像素素材回退
│   └── local_secrets.h.example
└── tools/
    ├── pack_moonlight.py     # 将本地素材目录打包为 main/generated_assets.h
    ├── pack_sprites.py       # 将本地 16x16 PNG 图集打包为 main/generated_sprites.h
    ├── ai_console.py         # 本地 Web 对话与思考流控制台（零前端依赖，仅需 pyserial）
    └── deepseek_bot.py       # 可选的 USB 串口桥接脚本
```

---

## 环境与硬件要求

- **开发板**：M5Stack StopWatch（ESP32-S3，8 MB Octal PSRAM，16 MB Flash，CO5300 468×466 QSPI AMOLED）
- **工具链**：ESP-IDF `v5.5.x`（本项目在 `v5.5.7` 上构建验证）
- **Python**：打包脚本零第三方依赖；网页控制台与桥接脚本需要 `pyserial`（可直接使用 ESP-IDF 自带的 Python 环境）。

---

## 快速开始

### 1. 配置本地密钥（可选，用于 Wi-Fi 直连 DeepSeek 与实时时间/天气）

复制示例文件并填写自己的信息（`main/local_secrets.h` 已被 `.gitignore` 忽略，不会被提交）：

```bash
cp main/local_secrets.h.example main/local_secrets.h
```

编辑 `main/local_secrets.h`：

```c
#pragma once
#define PFARM_WIFI_SSID      "YOUR_WIFI_SSID"
#define PFARM_WIFI_PASS      "YOUR_WIFI_PASSWORD"
#define PFARM_DEEPSEEK_KEY   "sk-..."
#define PFARM_DEEPSEEK_URL   "https://api.deepseek.com/chat/completions"
#define PFARM_DEEPSEEK_MODEL "deepseek-chat"
```

> 若不创建 `main/local_secrets.h`，固件仍可正常编译和离线游玩，Wi-Fi AI 会自动禁用。

### 2. 准备美术素材（可选）

项目支持三种素材模式：
1. **完整 MoonLight/Stardew 格式素材目录**：将本地自备素材目录放在项目下（如 `MoonLight Valley/`，已 gitignore），运行：
   ```bash
   python3 tools/pack_moonlight.py "MoonLight Valley"
   ```
   会生成 `main/generated_assets.h`（已 gitignore），构建系统会自动启用 `HAS_MOONLIGHT_ASSETS`。
2. **自定义 16×16 网格图集**：参考 [assets/README.md](assets/README.md)，运行 `python3 tools/pack_sprites.py assets/local/sheet.png` 生成 `main/generated_sprites.h`。
3. **无外部素材**：直接编译即可回退至内置程序化像素素材。

### 3. 编译与烧录

```bash
source /path/to/esp-idf/export.sh
idf.py set-target esp32s3
idf.py build
```

烧录到设备（如仅更新固件并**保留已有 NVS 存档**，只刷 `0x10000` 应用分区并使用 `--after watchdog_reset`）：

```bash
python -m esptool --chip esp32s3 -p /dev/cu.usbmodemXXXX -b 460800 \
  --before default_reset --after watchdog_reset write_flash \
  --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x10000 build/pocket_farm.bin
```

首次从空白 Flash 烧录时，使用 `idf.py -p /dev/cu.usbmodemXXXX flash` 写入引导程序、分区表与应用。

---

## 本地网页控制台 & 串口协议

插上 USB 数据线后启动网页控制台（仅监听本地 `127.0.0.1:8765`）：

```bash
python tools/ai_console.py --port /dev/cu.usbmodemXXXX
```

然后浏览器打开 `http://127.0.0.1:8765` 即可：
- 查看实时季节 / 日期 / 天气、金币、`2500/2500` 体力、水壶、FPS / CPU / SRAM 及 AI 状态；
- 实时观看 DeepSeek 每轮 `THINK` / `GOAL` / `CMD` / 缓存命中率与执行结果；
- 用中文直接向手表上的 DeepSeek 对话（即使 AI 暂停也会即时回复）；
- 设置/清除持久干预指令 `USER_HINT`，或直接下发游戏指令；
- 折叠展开查看内存上下文 `AI_CTX` 与原始串口日志。

> 重新烧录固件前，请先 `Ctrl+C` 停止 `ai_console.py` 以释放串口。

### 常用串口指令（115200，`\n` 结尾）

| 指令 | 说明 |
| --- | --- |
| `STATE` | 返回单行 JSON `AI_STATE {...}` |
| `AI_ON` / `AI_OFF` | 开启 / 暂停手表端 DeepSeek 自动游玩 |
| `CHAT <消息>` | 向当前会话发送 UTF-8 对话（支持中文） |
| `HINT <指令>` / `HINT_CLEAR` | 设置 / 清除每轮注入的持久干预指令 |
| `AI_CTX` | 导出当前多轮上下文 JSON `AI_CTX {...}` |
| `REALTIME 1` / `REALTIME 0` | 开启 / 关闭真实时间同步 |
| `CMD ...` | 直接执行游戏动作（如 `CMD TOWN`、`CMD FARM`、`CMD MINE`、`CMD FISH`、`CMD HOE 9 12`、`CMD ROAM`） |
| `RESET` | 清空存档并重置新游戏 |

---

## 版权与声明

- 请勿在本仓库中提交任何 API Key、Wi-Fi 密码或受版权保护的第三方游戏素材。
- `main/local_secrets.h`、`main/generated_assets.h`、`main/generated_sprites.h` 与 `MoonLight Valley/` 均已加入 `.gitignore`。
- 本项目为学习与 DIY 硬件折腾项目，与 ConcernedApe / *Stardew Valley* 官方无关联。
