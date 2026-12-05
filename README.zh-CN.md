# TouchUILaunch

[English](README.md) | [简体中文](README.zh-CN.md)

本项目用于启用各种PC游戏的触控UI

## 支持游戏列表

- 原神
- 崩坏·星穹铁道
- 绝区零
- 鸣潮
- 异环
- 明日方舟：终末地
- 明日方舟
- 星布谷地（源码构建实验功能，UI 已验证，输入修复测试中）

## 用法

1. 在 [Releases](https://github.com/Jerry12228/TouchUILaunch/releases) 下载适合自己启动方式的发布包。两个包采用以下固定命名，其中 `<version>` 替换为不含前缀 `v` 的发布版本号：

   | 发布包 | 压缩包文件名 | 内容与适用场景 |
   | --- | --- | --- |
   | **标准包（Standard）** | `TouchUILaunch-v<version>-win-x64-standard.zip` | 包含 `TouchUILaunch.exe`、共用的 `TouchUILaunch.dll` 和许可证。适合原神、星穹铁道、绝区零、鸣潮、终末地、明日方舟，以及通过 `--nte-official` 使用官方启动器启动异环的用户。不包含 `nte-login-host/`。 |
   | **异环独立登录包（NTE Login）** | `TouchUILaunch-v<version>-win-x64-nte-login.zip` | 包含标准包的全部内容，另附完整的 `nte-login-host/` 目录、运行时／依赖及其许可证。适合希望不启动官方启动器进程，直接登录国服／国际服异环的用户；也支持标准包的全部使用场景。 |

   **如何选择：**希望使用异环默认的独立登录方式，选择**异环独立登录包**；只玩其他游戏，或愿意通过异环官方启动器启动，选择**标准包**。标准包启动异环时必须选择官方中转方式（携带 `--nte-official`，或指定 `--nte-launcher` 路径），缺少登录宿主不会自动切换启动方式。两个包都需要已安装的游戏；异环独立登录仍会使用游戏安装目录内的 SDK 和配置文件。

   请完整解压，将 `TouchUILaunch.exe` 和 `TouchUILaunch.dll` 保持在同一目录下；使用独立登录包时保留完整的 `nte-login-host/` 目录。从源码构建请参阅[构建](#构建)。

2. 在该目录运行以下命令，将示例路径替换为你的游戏可执行文件路径

### 参数
本项目参数由**游戏选择、游戏路径、专用参数、其他参数**四部分构成

1. **游戏选择(必要)：**
- 原神：`--GI`
- 崩坏·星穹铁道：`--SR`
- 绝区零：`--ZZZ`
- 鸣潮：`--WW`
- 异环：`--NTE`
- 明日方舟：终末地：`--EF`
- 明日方舟：`--AK`
- 星布谷地（实验）：`--PP`

2. **游戏路径（必要）：**
使用`--game`指定游戏可执行文件路径，例如：
```sh
--game 'path/to/your/game/xxxx.exe'
```

3. **专用参数：**
- 异环

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--nte-region <地区>` | 可选 | 指定所启动的《异环》客户端区域 | `CN`或`Global` |
| `--nte-official` | 可选 | 携带此参数将需要官方启动器启动，具体操为运行本启动器，启动器开始等待游戏启动时使用官方启动器启动游戏 | 无 |
| `--nte-launcher <exe路径>` | 可选 | 指定官方启动器路径，用于使用官方启动器模式且本启动器找不到官方启动器时 | 字符串 |

- 终末地

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--ef-launcher <启动器Games.exe>` | 可选 | 指定终末地启动器路径 | 字符串 |

4. 其他参数

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |


示例：

```powershell
.\TouchUILaunch.exe --GI --game "path_to_root\GenshinImpact.exe"
.\TouchUILaunch.exe --SR --game "path_to_root\StarRail.exe"
.\TouchUILaunch.exe --ZZZ --game "path_to_root\ZenlessZoneZero.exe"
.\TouchUILaunch.exe --WW --game "path_to_root\Client\Binaries\Win64\Client-Win64-Shipping.exe"
.\TouchUILaunch.exe --EF --game "path_to_root\Endfield.exe" --log
.\TouchUILaunch.exe --AK --game "path_to_root\Arknights.exe" --log
.\TouchUILaunch.exe --PP --game "path_to_root\PetitPlanet.exe" --log
.\TouchUILaunch.exe --NTE --nte-region CN --game "path_to_cn_root\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe" --log
.\TouchUILaunch.exe --NTE --nte-official --game "path_to_root\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe" --log
.\TouchUILaunch.exe --GI --game "path_to_root\GenshinImpact.exe" --extra '-screen-width 1920 -screen-height 1080'
```

### 注意：
1. 请先退出目标游戏；异环还需退出官方启动器。
2. 日志位于启动器目录中的 `logs/`。异环携带 `--log` 时还会记录有数量与时长上限的输入诊断，供触控／拖动问题排查。
3. 异环只有一个已安装区域时可自动识别客户端，无须`--nte-region`指定。
4. 异环官方方式不能与 `--nte-region` 同时使用。
5. 终末地启动依赖官方启动器，默认自动查找，找不到时请使用`--ef-launcher <Games.exe>`指定。请保持 TouchUILaunch 运行至游戏退出。

### 星布谷地实验功能

构建当前分支后，使用完整安装的客户端运行 `--PP --game <PetitPlanet.exe> --log`。实现调用游戏原有的 TouchScreen 切换链路，拦截后续设备切换，并选择触控 UI 预制体。1.0.0 的触控 UI 切换已由用户确认；独立指针与虚拟触摸回流过滤的预览版已改善摇杆／视角同时操作及触摸拖动；目前鼠标和触控仍有相近程度的视角晃动，按用户要求暂时搁置排查。本机触屏验收单独记录。分析证据与验收步骤见 [PP internals](docs/PP_INTERNALS.md)。此实验功能不代表现有发布包已支持。

### 异环已知问题

- 每次打开手机／ESC 菜单后，第一次触摸滑动仍会失败；松开手指再滑动可翻页，关闭重开后会再次出现。
- 设置列表在手指按住拖动时，滚动距离仍大于手指移动距离。


## TODO

- 支持更多游戏

一个梦想：有一天能有能力自己维护这个项目（一个农学生的幻想）


## 构建

### 需求

- Windows x64、
- Visual Studio 2022 (安装“使用 C++ 的桌面开发”工作负载（包含 MASM x64）)
- CMake >= 3.24

在仓库根目录执行：

```powershell
.\scripts\build.ps1
```

此脚本将打包一个启动器 EXE 和一个共用载荷 DLL。
绝区零、异环、终末地和明日方舟均使用 `TouchUILaunch.dll`；

异环直接登录需单独的 `nte-login-host/` 目录，使用以下命令构建。
```powershell
.\scripts\full.ps1 -NteLoginHost
```

此模式还需要 .NET 10 SDK，并会还原固定版本的 Avalonia 依赖。
分发时请保留完整 `dist/nte-login-host/` 目录和随包许可证。
详见 [开发说明](docs/DEVELOPMENT.md#optional-nte-login-host)。

## 致谢

- [HDE64](https://github.com/TsudaKageyu/minhook/tree/8af6b4acae5a9388fd742b56fa79ece89d96f823/src/hde)（[BSD-2-Clause](https://github.com/TsudaKageyu/minhook/blob/8af6b4acae5a9388fd742b56fa79ece89d96f823/LICENSE.txt)）：用于 x64 指令解码、特征定位与指令分析。
- [Genshin_StarRail_fps_unlocker](https://github.com/winTEuser/Genshin_StarRail_fps_unlocker)（[MIT](https://github.com/winTEuser/Genshin_StarRail_fps_unlocker/blob/main/LICENSE)）：用于旧版原神相关代码及当前星穹铁道 UI 特征与执行逻辑的移植。
- [MinHook](https://github.com/TsudaKageyu/minhook)（[BSD-2-Clause](https://github.com/TsudaKageyu/minhook/blob/v1.3.4/LICENSE.txt)）：用于异环、终末地与明日方舟的原生函数钩子。
- [Hi3Helper.Plugin.NTE](https://github.com/maxinglo/Hi3Helper.Plugin.NTE)（[MIT](https://github.com/maxinglo/Hi3Helper.Plugin.NTE/blob/79863eeb2daa04d7558c54e2e6dc9a733102217e/LICENSE)）：用于改编异环独立登录宿主及其区域 SDK 登录流程。
- [Better-Endfield](https://github.com/Dr-hydra/Better-Endfield)（[AGPL-3.0-only](https://github.com/Dr-hydra/Better-Endfield/blob/c33ec5e48742d4d543e8a4edc3607b98a0409a43/LICENSE)）：参考其终末地移动 UI 切换、官方启动器父进程方案及 UI 指针处理的研究。
- [endfield-touch-patch](https://github.com/orangetooth/endfield-touch-patch)（[MIT](https://github.com/orangetooth/endfield-touch-patch/blob/55a4553a126da4efc29623d03f47e881e4f1fd0e/LICENSE)）：参考其终末地触摸与鼠标共用 UI 指针状态所导致问题的分析及修复思路。

## 协议

**如各公司希望移除本仓库，请提交issue或通过其他方式联系我。**

本项目采用 GNU 通用公共许可证第 3 版（仅限该版本，`GPL-3.0-only`）。完整条款见 [LICENSE](LICENSE)。
