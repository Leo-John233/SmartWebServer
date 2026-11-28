# SmartWebServer 开发维护指南

面向 OnStep 和 OnStepX 的网页控制与网络通信固件，支持 ESP8266 和 ESP32

本分支保留原生网页与控制协议，并维护中文界面、网页配网、坐标输入和板载功能扩展

项目介绍见 [仓库首页](../README.md)，本文说明工程配置、开发维护和本地验证，历史修改见 [修改日志](CHANGELOG.md)

## 快速开始

### 准备工程

1. 使用 Arduino IDE 打开根目录的 [SmartWebServer.ino](../SmartWebServer.ino)
2. 安装与硬件匹配的 ESP8266 或 ESP32 开发板支持包
3. 检查 [Config.h](../Config.h)、[Extended.config.h](../Extended.config.h) 和 [引脚映射](../src/pinmaps/)
4. 选择正确的开发板与串口，完成编译和烧录

固件不依赖 Node 或 Vue，网页资源随固件编译并由设备提供

| 配置项 | 当前默认值 | 说明 |
| --- | --- | --- |
| `OPERATIONAL_MODE` | `WIFI` | 网络工作模式 |
| `SERIAL_BAUD_DEFAULT` | `9600` | 与主控开始通信时使用的串口速率 |
| `SERIAL_BAUD` | `115200` | 目标工作串口速率，需要与主控配置匹配 |
| `DISPLAY_LANGUAGE` | `L_cn` | 网页显示语言，修改后重新编译 |
| `DISPLAY_WEATHER` | `OFF` | 环境数据显示开关 |
| `RA_BRAKE_PROTECTION` | `ON` | 赤经轴抱闸保护，需要匹配的硬件与驱动反馈 |

烧录前必须核对抱闸配置、引脚占用和实际接线，具体要求见下方的网络活动灯与赤经轴抱闸说明

### 编译命令

在仓库根目录执行，与实际开发板匹配的两个示例目标如下

```powershell
# ESP8266 NodeMCU 1.0
arduino-cli compile --clean --jobs 1 --warnings all --fqbn esp8266:esp8266:nodemcuv2 .

# ESP32 Dev Module
arduino-cli compile --clean --jobs 1 --warnings all --fqbn esp32:esp32:esp32 .
```

验证两个平台时依次执行，构建目录与临时文件放在本地忽略目录 `tests/output/` 下

### 连接设备

以下默认值仅适用于设备尚未保存自定义网络设置的情况

| 项目 | 默认值 |
| --- | --- |
| 设备热点名称 | `ONSTEPX` |
| 热点连接密码 | `password` |
| 热点访问地址 | <http://192.168.0.1/> |
| 网络页面管理密码 | `password` |

连接热点后打开设备地址，先确认与 OnStep 或 OnStepX 主控的通信状态，再使用控制功能

热点密码与网络页面管理密码独立设置，实际名称、密码和地址以设备保存的配置为准

升级前记录 Wi-Fi 和其他重要设置，存储格式变化时可能需要重新配置

## 代码与文档

| 路径 | 内容 |
| --- | --- |
| [README.md](../README.md) | 项目介绍与文档入口 |
| [DEVELOPMENT.md](DEVELOPMENT.md) | 工程配置与开发维护指南 |
| [CHANGELOG.md](CHANGELOG.md) | 按日期整理的修改与验证记录 |
| [demo/README.md](../demo/README.md) | 本地演示说明与运行方法 |
| [SmartWebServer.ino](../SmartWebServer.ino) | 固件入口与初始化 |
| [Config.h](../Config.h) | 主要编译配置 |
| [Extended.config.h](../Extended.config.h) | 网络和管理配置 |
| [src/pages/](../src/pages/) | 页面、表单和状态接口 |
| [src/extensions/](../src/extensions/) | 界面、配网、抱闸、状态与坐标扩展 |
| [src/locales/](../src/locales/) | 多语言资源 |
| [src/pinmaps/](../src/pinmaps/) | 平台引脚映射 |
| [src/extensions/README.md](../src/extensions/README.md) | 扩展接入点与上游合并说明 |

本分支跟踪固件入口、配置、固件源码、各级 README、开发指南、修改日志、许可证和 Git 忽略规则

测试、对照和演示脚本仅保留在本地，依赖、缓存及编译产物不加入版本控制

下文中的测试与预览命令仅适用于已保留相应工具的环境，仅检出仓库时可直接编译固件

## 网页与设备控制

- 控制器、赤道仪、网络、调焦器、旋转器、辅助设备和编码器页面按设备能力显示
- 页面采用灰黑与暗红主题，桌面使用侧栏，手机使用底部导航和更多菜单
- 标签使用原生整页链接，支持表单提交和浏览器前进后退
- 跟踪、方向移动、导星、回零、停放、校准、限位、星表和 PEC 沿用原有控制接口
- 新增 JNOW 赤经赤纬输入，设备依次接受赤经和赤纬后才执行 GOTO 或同步
- 坐标校验失败或连接中断时显示结果，不自动重发运动命令
- 位置与限位采用只读和编辑两种状态，取消恢复原值，保存使用原始参数接口
- 编码器、环境数据和其他附件功能取决于编译配置、硬件与主控能力
- 显示语言在编译时选择，界面文字集中维护在 `src/locales/`

### 页面加载与状态刷新

Wi-Fi 页面通过带内容哈希的 `/sws.css?v=...` 和 `/sws.js?v=...` 引用公共样式与脚本。固件从 Flash 直接发送预压缩 Gzip 数据，带固定长度及一年不可变缓存。页面专用样式、脚本及本地化文案仍随 HTML 输出

支持 Gzip 的客户端在首次访问时下载两个资源，之后由浏览器缓存复用。未声明接受 Gzip 或声明 `gzip;q=0` 的客户端收到完整内联页面。此类客户端直接请求资源地址时收到 HTTP 406。改动公共模板后执行 `python src/extensions/ui/generate-assets.py`，可用 `--check` 校验生成结果

- 完整样式位于正文前，导航先输出，界面增强脚本随后输出
- 内联资源通过共用缓冲发送，单段不超过 1024 字节
- 同一页面最多保留一个在途状态请求，操作命令优先于下一次状态读取
- 默认刷新间隔为 1000 ms，操作结束后进入 5 秒快速反馈窗口，间隔为 400 ms
- 页面隐藏、离开或开始切换时暂停旧页面轮询，返回页面后恢复
- 慢响应不叠加请求，失败后逐步降低读取频率，恢复后重新读取
- 客户端断开后停止后续模板和只读参数查询，已提交的控制操作继续按原流程处理
- 运动停止确认未完成时等待停止队列，最多等待 5 秒，超时留在原页供重试
- 首页首次获取控制器快照和处理表单时同步读取状态，普通访问复用后台快照，驱动监控只查询已识别的可选轴

### ESP8266 2.4.2 STA 验证

ESP8266 HTTP 包装沿用 SDK 的连接状态机，空请求槽和响应后的关闭分别等待 400 ms 和 100 ms。写入无进展超时为 1500 ms，短写后立即关闭连接并停止输出。STA 与 AP+STA 在关联前设置无线模式、省电策略、主机名和静态地址

| 20 ms 调度模拟 | SDK 基线 | 当前实现 |
| --- | ---: | ---: |
| 1 条空连接排在真实请求之前 | 5040 ms | 440 ms |
| 3 条空连接排在真实请求之前 | 15120 ms | 1320 ms |
| 响应后连接未被客户端关闭 | 2040 ms | 140 ms |
| 半开连接持续无写入进展 | 60016 ms，继续写 12 次 | 1501 ms，首次失败后关闭 |

首页测量由 `0fdfdc02` 和当前 C++ 渲染处理同一组模拟主控数据，数据量为 HTTP 正文字节，不含 TCP/HTTP 头。首次访问包含 8265 B CSS 和 2580 B JS，两项各发送一次

| 首页访问 | 基线正文 | 当前正文 | HTML 非空发送次数 |
| --- | ---: | ---: | ---: |
| 首次访问 | 122997 B | 87547 B | 361 → 315 |
| 资源命中缓存 | 122997 B | 76702 B | 361 → 315 |

本机 Edge 验证同一首页在无缓存与有缓存下的样式和脚本，覆盖 390 px 和 1440 px。SDK 调度模拟、固定数据渲染与浏览器验证均为软件测量，待实板 STA 冷启动和持续访问压测验证真实传输与任务调度

## 网页配网

### 使用流程

1. 连接设备热点，进入网络页面并输入管理密码
2. 查看当前连接状态，需要更新网络列表时点击刷新
3. 选择目标网络，输入密码，隐藏网络通过其他网络手动添加
4. 按需要选择 DHCP 或填写静态 IP、网关和子网掩码
5. 点击连接，等待实际连接结果
6. 连接成功后，可使用设备在路由器网络中的 IP 访问网页

### 保存与显示规则

- 新网络的参数和密码先用于连接验证，成功后才替换原有凭据
- 验证期间保存其他设置，不会提前写入待验证的密码
- STA 开关意图单独提交，重启后恢复已保存的开关状态
- 原样保存已连接网络不会重复写入设置或主动断开连接
- 已提交的密码只在当前页面内暂存，刷新或离开页面后清除
- 设备状态接口只返回是否记住密码，不返回密码内容
- 成功提示显示 5 秒，错误提示显示 8 秒，普通状态轮询不重播旧提示
- 网络名称最多 31 字节，STA 密码最多 63 字节，热点密码最多 31 字节

### 扫描与连接恢复

| 场景 | 当前行为 |
| --- | --- |
| 进入网络页或切页返回 | 只读取状态，不自动扫描或重新连接 |
| 首次开启 STA 且没有已知网络 | 自动搜索可用网络 |
| 已有已知网络 | 开启后直接尝试连接 |
| 手动连接或后台连接进行中 | 暂停扫描，保留 SDK 处理短暂失败的机会 |
| 单次连接 | 只发起一次连接，等待窗口为 25 秒 |
| 手动配网失败 | 停止本次尝试，保留热点与 STA 接口，等待用户处理 |
| 已保存网络短暂断线 | 先允许 SDK 恢复，30 秒后补充后台连接 |
| 后台连接超时 | 再等待 30 秒后允许恢复，热点有客户端时暂缓主动重连 |
| 用户关闭 STA | 停止后台重连并关闭 STA 接口 |

热点与路由器应使用不同网段，静态地址和连接后的 DHCP 地址都会进行冲突检查

AP 与 STA 可以同时工作，连接路由器后热点会跟随路由器信道，手机短暂断开时需要重新连接

修改热点名称或地址后，使用新名称或新地址重新访问

DHCP 主机名由 `HOST_NAME` 转为小写，当前为 `onstep-sws`，mDNS 名称由 `MDNS_NAME` 单独配置

### 状态与诊断

登录后访问 `/net-wifi?action=status`，可读取运行时间和连接状态

ESP8266 还提供最近一次启动原因、重置信息、空闲堆内存、无线模式和热点客户端数量

诊断读取不切换无线模式、不重启热点，也不向 OnStep 串口发送诊断内容

连接与恢复时序分别维护在 `src/extensions/network/StationConnection.h` 和 `StationReconnect.h`

## 网络活动灯与赤经轴抱闸

IO2 继续承担网络活动灯。抱闸模块独占 IO5，电路约定为 HIGH 松闸、LOW 抱闸。SWS 的 `RA_BRAKE_PROTECTION` 决定网页控件是否显示和初始电平。编译为 OFF 时，IO5 从初始化起持续为 HIGH；停稳后主控确认保存 OFF，SWS 停止周期性抱闸问答。首次安装和切换编译模式需要两端在线。

自动模式由 SWS 在原有 LX200 串口上发送 `:GXbMP#`，上报本地模式及引脚电平。OnStepX 返回 `LSVV#`，包含抱闸目标、状态与驱动快照；网页显示直接复用快照。正常周期为 1000 ms，失败后按 200 ms 复测。自动模式下连续三次抱闸问答失败或连续三次主控身份识别失败后，SWS 暂停抱闸问答；距上次有效抱闸回复至少 4000 ms，且若回复后又有未确认发送，距最后一次发送事务结束至少 3200 ms，才自动落闸并锁存故障。后一条件留出主控 3000 ms 失联停机的时间，单向丢失回复时可能延长等待。

手动解锁立即将 IO5 拉为 HIGH，并在当前端口可通信时发送 `:GXbH1#`。主控收到后暂停自动抱闸保护，允许赤道仪运动；原生启动归位授权、限位和其他运动限制仍然有效。抱闸故障、失联或驱动未知时均可手动解锁，失联期间 SWS 保持 HIGH；主控身份恢复后在当前端口继续发送 H。手动状态仅在当前运行期间有效，不保存到设置，SWS 重启后恢复已保存的保护开关。主控仍保留 3000 ms 通信看门狗和 P=0 时的停机保护。

通信正常时退出手动，SWS 发送自动或关闭请求并等待主控先停机、回复目标后更新输出。主控回复手动准入成功后清除旧失联记录；若退出时仍有未确认发送、尚未恢复的失联保护或身份识别失败，则先停止发送，HIGH 保持至上述 4000 ms 和 3200 ms 条件均满足，随后落闸并锁存故障。故障锁存后，通信恢复不会自动松闸，须请求复位并由在线主控确认。上述计时依赖两板各自的任务调度和正常硬件运行，不代表机械接合时间。

开机探测 2 秒仍未收到有效 RA 驱动反馈时，主控停止抱闸驱动回读并返回 `06FF#`。网页显示“驱动器状态：未知”，可手动解锁，退出手动后恢复抱闸。此前出现过有效驱动反馈时，运行中超龄或硬故障仍进入驱动保护流程。

端口发现和波特率协商只在启动时进行，主控识别成功后才启动网页服务。运行中按原版状态轮询在当前波特率和引脚上用 `:GVP#` 重新识别主控。普通功能查询失败不计作身份恢复失败；成功的身份回复清零计数。身份持续失败时暂停抱闸问答；身份恢复后，手动模式恢复 H 轮询，自动模式满足保护条件后继续问答。若主控恢复到不同的波特率，需重新启动 SWS 才会再次进行端口发现。

编译关闭抱闸时，IO5 从初始化起保持 HIGH，SWS 不注册抱闸任务；沿用已有状态轮询，在主控在线时同步关闭声明，确认后停止发送。

IO5 反馈只反映输出电平。实板须分别核对串口两个方向单独断开、主控停止调度、SWS 单独复位，以及驱动故障时的 STEP、使能、线圈与机械响应。SWS 单独重启会直接执行引脚初始化，绕过运行中的失联计时。

## 开发维护

### 扩展职责

| 目录 | 维护内容 |
| --- | --- |
| `src/extensions/ui/` | 配色、布局、导航、编辑器与界面资源输出 |
| `src/extensions/network/` | 配网处理、连接恢复和 DHCP 主机名 |
| `src/extensions/network/ui/` | 配网样式、模板和浏览器脚本 |
| `src/extensions/boardIo/` | 活动灯、设置存储与网页入口 |
| `src/extensions/brake/` | 抱闸引脚、短问答、驱动快照与失联复测 |
| `src/extensions/status/` | 驱动反馈解析和状态文本 |
| `src/extensions/mount/` | 坐标输入校验与请求处理 |
| `src/extensions/web/` | 路由登记与网络活动通知 |

原模块仍负责设备能力判断、页面参数、存储、协议和命令处理，具体接入位置见 [扩展维护说明](../src/extensions/README.md)

### 上游合并

已集成的原版对照版本为 SWS 2.10h，提交 `193a81809f5b19b3afa2a8c58f18291c2f0b0475`

原版分支为 `SmartWebServer-Original`，开发分支保留本地提交历史，后续更新通过 GitHub Pull Request 审查和合并

1. 保留上游的协议与业务修复，再按扩展接入清单核对本地功能
2. 逐项检查路由、登录限制、设备能力条件、表单名称、卡片标识和 AJAX 键值
3. 保留轴参数边界、附件目标、编码器默认值、时区和长文本缓冲区修复
4. 合并后更新已集成的原版提交编号，重新执行适用的验证

本地保留对照工具时，可运行只读检查

```powershell
node tools/upstream-audit.cjs origin/SmartWebServer-Original
```

工具只检查本地引用，不自动更新远端、不下载或合并文件

文件交集只是审查提示，不能保证后续合并没有文本冲突

## 验证说明

### 本地预览

需要本地保留演示与测试脚本，并安装 Node、g++ 和相应浏览器依赖

```powershell
npm ci --prefix tests --ignore-scripts
node demo/server.cjs
```

预览说明见 [demo/README.md](../demo/README.md)，模拟状态不代表实机数据

### 常用检查

以下命令在仓库根目录运行，浏览器检查通常还需要安装 Edge 和 Playwright 依赖

| 检查内容 | 本地命令 |
| --- | --- |
| 当前 STA/抱闸综合回归 | `node tests/sta-brake-suite.cjs`（顺序运行，报告项也会记录） |
| 原版接口与命令 | `node tests/page-interfaces.cjs` |
| 模板输出与首屏 | `node tests/page-template.cjs` 和 `node tests/native-first-paint.cjs` |
| STA HTTP 队列与写超时 | `node tests/http-head-of-line-audit.cjs`、`node tests/page-write-timeout-audit.cjs` |
| STA 初始化与 AP 回退 | `node tests/wifi-init-order.cjs` |
| 首页正文、Gzip 与缓存 | `node tests/page-send-metrics.cjs`、`node tests/cached-assets-browser.cjs` |
| 导航与状态轮询 | `node tests/native-navigation.cjs` 和 `node tests/page-performance.cjs` |
| 配网后端与连接历史 | `node tests/network-wifi-backend.cjs` 和 `node tests/network-wifi-history.cjs` |
| 配网界面与提示 | `node tests/network-wifi-ui.cjs <输出目录>` 和 `node tests/network-feedback.cjs` |
| 页面多语言与布局 | `node tests/pages-languages.cjs <输出目录>` 和 `node tests/locales.cjs` |
| 坐标与设备参数 | `node tests/coordinate-input.cjs` 和 `node tests/axis-page.cjs <HTML输出路径>` |
| 抱闸策略、调度与回复缓存 | `node tests/brake-policy.cjs`、`node tests/brake-task-scheduling.cjs`、`node tests/brake-gxu1-cache.cjs` 和 `node tests/board-io-backend.cjs` |
| 重启与设置保存 | `node tests/brake-reboot.cjs` 和 `node tests/nv-critical-commit.cjs` |
| 第三方命令转发 | `node tests/tracking-transport.cjs` |

全部语言的工具链检查使用 `node tests/firmware-languages.cjs <compile_commands.json> <输出目录>`

编译清单由 Arduino CLI 的 `compile --only-compilation-database` 生成，语言切换在隔离副本中进行

上一轮历史结果（`tests/output/sta-brake-20261102/`）：2026-11-02 本地 71 项串行回归完成，64 项断言通过、7 项诊断报告生成、0 项失败；源码哈希保护确认测试没有修改固件源码。ESP8266 nodemcuv2 与 ESP32 `esp32:esp32:esp32` clean build 均通过，均为 jobs 1、warnings all。ESP8266 程序 633800 字节、静态 RAM 50620 字节、可用 31300 字节；ESP32 程序 1184081 字节、静态 RAM 53012 字节、可用 274668 字节。两个构建各有 459 个源码、头文件和配置文件与构建快照一致。本轮 72 项回归与 ESP8266 验证结果见[扩展验证记录](../src/extensions/README.md)。

上一轮同轮用实际 Xtensa 对象、按最终 ESP8266 编译参数生成 AF1 对照，测得五个页面入口帧如下：

| 页面入口 | AF1（字节） | 上一轮构建（字节） | 差值 |
| --- | ---: | ---: | ---: |
| Root / `handleRoot()` | 96 | 96 | 0 |
| Mount / `handleMount()` | 80 | 80 | 0 |
| Focuser / `handleFocuser()` | 80 | 80 | 0 |
| Rotator / `handleRotator()` | 96 | 96 | 0 |
| Aux / `handleAux()` | 272 | 272 | 0 |

AF1 在这五个入口中没有 240 字节局部临时数组，因此上一轮不宣称减少了 240 字节。入口帧仅表示函数 prologue 对栈指针的调整，不代表调用链峰值或总运行栈。两个平台的十种语言各检查 46 个页面/扩展翻译单元均通过；ESP32 语言检查中的可选 PCH 全量矩阵仍检查全部文件，记录了 20 个当前语言副本上的有效 `.gch` 命中。双平台 12 个归档文件的 SHA-256 与原构建文件一致。上一轮最终日志保留一个 `StateMount.cpp` signed/unsigned 比较警告和一个 ESP32 SDK `esp32-hal-uart.c` 非 void 函数返回值警告。上一轮 953 个临时目录清理完成，所有报告和构建证据均保留。

程序、截图、快照和日志统一放在 `tests/output/`，该目录不提交到 Git

### 已知限制

- 编译通过只说明代码可构建，不能证明真实无线、串口和机械动作正常
- ESP-07S 曾出现热点可见但终端掉线或暂时无法加入的情况，仍需实机定位
- 切页卡顿和偶发空白需要结合设备运行时间、复位原因、连接状态与串口反馈验证
- ESP8266 的多个 HTTP 连接仍由单个服务器任务依次处理。面向实板的 STA 压测还需测量半开客户端、空预连接和连续页面操作叠加后的响应与抱闸任务调度
- 页面发送或其他高优先级同步工作若阻塞采样任务，反馈年龄会进入待重新采样状态；超龄本身不会触发停止或抱闸，实际查询失败、驱动故障、断联和关闭保护仍会请求停止。停止后两条新静止反馈尚未到达前输出保持 HIGH；协作式任务不提供硬实时保证
- 新增坐标输入仅支持 JNOW 赤经赤纬，尚未提供 J2000 或方位高度转换
- 不同日期的验证对应各自的源码快照，历史结果不能直接视为当前设备验证结果

## 修改记录

历史修改、回归数据和构建结果集中记录在 [修改日志](CHANGELOG.md)

## 项目来源与许可

基于 [Howard Dutton 的 SmartWebServer](https://github.com/hjd1964/SmartWebServer) 维护

使用 GNU GPL v3 许可证，具体条款见 [LICENSE](../LICENSE)
