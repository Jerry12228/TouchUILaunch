# TouchUILaunch

[English](README.md) | [简体中文](README.zh-CN.md)

本项目用于启用各种PC游戏的触控UI以方便使用Moonlight+Sunlight串流方案或原生触控屏进行游戏。

> **使用前请阅读[风险提示与免责声明](DISCLAIMER.md)。** 本项目是独立第三方工具，部分模块会加载 DLL、安装钩子或修改游戏运行时状态，异环独立登录使用已安装的 SDK。使用可能违反游戏协议，导致账号限制或封禁、崩溃及数据／进度损失。测试通过不保证账号安全或后续兼容性；在适用法律允许的范围内按现状提供，不作保证。

本声明的风险告知覆盖全部历史、当前及未来版本、源码／自行构建版本和所有分发形式及组件。使用任何版本均应核查实际使用的游戏、地区、渠道、账号及服务当时依法适用的协议和规则；版本较旧不构成豁免。责任限制的适用及历史权利义务见[适用范围与版本覆盖](DISCLAIMER.md#适用范围与版本覆盖)。

## 支持游戏列表

- [原神](#原神)
- [崩坏·星穹铁道](#崩坏星穹铁道)
- [绝区零](#绝区零)
- [鸣潮](#鸣潮)
- [异环](#异环)
- [明日方舟：终末地](#明日方舟终末地)
- [明日方舟](#明日方舟)
- [星布谷地](#星布谷地)
- [蓝色星原](#蓝色星原)
- [无限暖暖](#无限暖暖)
- [燕云十六声](#燕云十六声)

## 使用方法

### 下载：

在 [Releases](https://github.com/Jerry12228/TouchUILaunch/releases) 下载适合自己启动方式的发布包。两个包采用以下固定命名，其中 `<version>` 替换为不含前缀 `v` 的发布版本号：

   | 发布包 | 压缩包文件名 | 内容与适用场景 |
   | --- | --- | --- |
   | **标准包（Standard）** | `TouchUILaunch-v<version>-win-x64-standard.zip` | 包含 `TouchUILaunch.exe`、共用的 `TouchUILaunch.dll` 和许可证。适合原神、星穹铁道、绝区零、鸣潮、终末地、明日方舟、星布谷地、蓝色星原、无限暖暖、燕云十六声，以及通过 `--nte-official` 使用官方启动器启动异环的用户。不包含 `nte-login-host/`。 |
   | **异环独立登录包（NTE Login）** | `TouchUILaunch-v<version>-win-x64-nte-login.zip` | 包含标准包的全部内容，另附完整的 `nte-login-host/` 目录、运行时／依赖及其许可证。适合希望不启动官方启动器进程，直接登录国服／国际服异环的用户；也支持标准包的全部使用场景。 |

   **如何选择：**希望使用异环默认的独立登录方式，选择**异环独立登录包**；只玩其他游戏，或愿意通过异环官方启动器启动，选择**标准包**。标准包启动异环时必须选择官方中转方式（携带 `--nte-official`，或指定 `--nte-launcher` 路径），缺少登录宿主不会自动切换启动方式。两个包都需要已安装的游戏；异环独立登录仍会使用游戏安装目录内的 SDK 和配置文件。

   请完整解压，将 `TouchUILaunch.exe` 和 `TouchUILaunch.dll` 保持在同一目录下；使用独立登录包时保留完整的 `nte-login-host/` 目录。从源码构建请参阅[构建](#构建)。

在解压目录运行对应游戏的命令，并将示例路径替换为你的游戏可执行文件路径。

### 原神

当前源码已通过已提供的 7.1–7.3 `GenshinImpact.exe` 和国服 7.3 `YuanShen.exe` 静态适配检查。
0.6.2 无法识别该国服 7.3 构建，请使用 0.6.3 或更新版本。
用户已于 2026-12-16 确认国服 7.3 实机测试通过；具体范围及此前客户端的验收记录见 [GI 验证说明](docs/GI_TOUCH.md)。

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--GI` | 必要 | 指定目标游戏为原神 | 无 |
| `--game '<原神可执行文件路径>'` | 必要 | 指定游戏路径 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --GI --game "path_to_root\GenshinImpact.exe"
.\TouchUILaunch.exe --GI --game "path_to_root\GenshinImpact.exe" --extra '-screen-width 1920 -screen-height 1080'
```

### 崩坏·星穹铁道

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--SR` | 必要 | 指定目标游戏为崩坏·星穹铁道 | 无 |
| `--game '<星穹铁道可执行文件路径>'` | 必要 | 指定游戏路径 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --SR --game "path_to_root\StarRail.exe"
```

### 绝区零

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--ZZZ` | 必要 | 指定目标游戏为绝区零 | 无 |
| `--game '<绝区零可执行文件路径>'` | 可选（建议指定） | 指定游戏路径；省略时仅尝试有限的相对目录，不会自动扫描所有安装位置 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --ZZZ --game "path_to_root\ZenlessZoneZero.exe"
```

### 鸣潮

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--WW` | 必要 | 指定目标游戏为鸣潮 | 无 |
| `--game '<鸣潮可执行文件路径>'` | 必要 | 指定游戏路径 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --WW --game "path_to_root\Client\Binaries\Win64\Client-Win64-Shipping.exe"
```

### 异环

`--NTE` 默认使用 **DLL 注入模式**（首选，可完整切换触控导航并处理 PC 键位提示）。如需使用无注入备选方案，可附加 `--nte-no-inject`（同时兼容默认独立登录与 `--nte-official` 官启）。

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--NTE` | 必要 | 指定目标游戏为异环 | 无 |
| `--game '<异环可执行文件路径>'` | 必要 | 指定游戏路径（自行选择HD或UHD） | 字符串 |
| `--nte-region <地区>` | 可选 | 指定所启动的《异环》客户端区域 | `CN`或`Global` |
| `--nte-official` | 可选 | 携带此参数将使用官方启动器启动：先运行本启动器，待官方启动器弹出后点击开始游戏 | 无 |
| `--nte-launcher <exe路径>` | 可选 | 指定官方启动器路径，用于官方启动器模式且本启动器无法自动识别时 | 字符串 |
| `--nte-no-inject` | 可选 | 启用无注入备选模式（不加载 `TouchUILaunch.dll`，使用云游戏触控参数与临时只读 `Engine.ini`） | 无 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --NTE --nte-region CN --game "path_to_cn_root\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe" --log
.\TouchUILaunch.exe --NTE --nte-official --game "path_to_root\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe" --log
.\TouchUILaunch.exe --NTE --nte-no-inject --game "path_to_cn_root\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe" --log
.\TouchUILaunch.exe --NTE --nte-no-inject --nte-official --game "path_to_root\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe" --log
```


### 明日方舟：终末地

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--EF` | 必要 | 指定目标游戏为明日方舟：终末地 | 无 |
| `--game '<终末地可执行文件路径>'` | 必要 | 指定游戏路径 | 字符串 |
| `--ef-launcher <启动器Games.exe>` | 可选 | 指定终末地官方启动器路径（Games.exe），默认自动查找，找不到时需指定 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --EF --game "path_to_root\Endfield.exe" --log
.\TouchUILaunch.exe --EF --game "path_to_root\Endfield.exe" --ef-launcher "path_to_launcher\Games.exe" --log
```

### 明日方舟

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--AK` | 必要 | 指定目标游戏为明日方舟 | 无 |
| `--game '<明日方舟可执行文件路径>'` | 必要 | 指定游戏路径 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --AK --game "path_to_root\Arknights.exe" --log
```

### 星布谷地

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--PP` | 必要 | 指定目标游戏为星布谷地 | 无 |
| `--game '<星布谷地可执行文件路径>'` | 必要 | 指定游戏路径 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --PP --game "path_to_root\PetitPlanet.exe" --log
```

### 蓝色星原

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--AP` | 必要 | 指定目标游戏为蓝色星原 | 无 |
| `--game '<蓝色星原可执行文件路径>'` | 必要 | 指定游戏路径 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |


```powershell
.\TouchUILaunch.exe --AP --game "path_to_root\AzurPromilia.exe" --log
```

### 无限暖暖

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--IN` | 必要 | 指定目标游戏为无限暖暖 | 无 |
| `--game '<X6Game-Win64-Shipping.exe 路径>'` | 必要 | 指定游戏路径 | 字符串 |
| `--in-launcher '<xstarter.exe、launcher.exe 或 InfinityNikki.exe>'` | 可选 | 1. 指向 xstarter.exe（如 ...\1.3.4\xstarter.exe）：自动带 -skiplauncher 跳过官启界面启动。<br>2. 指向 launcher.exe：直接打开可见官启主界面（不会再去查找旁边的 xstarter.exe）。<br>3. 指向 InfinityNikki.exe：直接作为引导入口启动（不带 -skiplauncher）。 | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向官方启动入口追加一段参数 | 字符串 |

```powershell
.\TouchUILaunch.exe --IN --game "path_to_root\X6Game\Binaries\Win64\X6Game-Win64-Shipping.exe" --log
```

只有需要可见官启主界面时，才把 `--in-launcher` 指向 `launcher.exe`。右上角功能图标下方的文字由游戏内 **设置 → 功能 → 开启功能入口名称显示** 控制，可按需开关。

### 燕云十六声

| 参数名 | 必要性 | 功能 | 值 |
|----------|---|---|---|
| `--WWM` | 必要 | 指定目标游戏为燕云十六声（支持 `wwm.exe` / `yysls.exe`） | 无 |
| `--game '<wwm.exe 或 yysls.exe 路径>'` | 必要 | 指定游戏可执行文件路径（如 `Engine\Binaries\Win64r\wwm.exe`） | 字符串 |
| `--log` | 可选 | 携带此参数启用控制台日志输出，否则静默 | 无 |
| `--extra '<额外参数>'` | 可选 | 启动时向游戏原样追加一段启动参数 | 字符串 |

示例：

```powershell
.\TouchUILaunch.exe --WWM --game "path_to_root\Engine\Binaries\Win64r\wwm.exe" --log
```

### 注意：

1. 请先退出目标游戏和目标游戏使用的官方启动器。
2. 日志位于启动器目录中的 `logs/`。异环携带 `--log` 时还会记录有数量与时长上限的输入诊断，供触控／拖动问题排查。
3. 异环只有一个已安装区域时可自动识别客户端，无须`--nte-region`指定。
4. 异环官方方式不能与 `--nte-region` 同时使用。


### 异环已知问题

- 每次打开手机／ESC 菜单后，第一次触摸滑动仍会失败；松开手指再滑动可翻页，关闭重开后会再次出现。
- 设置列表在手指按住拖动时，滚动距离仍大于手指移动距离。

### 星布谷地已知问题与实测范围

- 鼠标和触控拖动目前仍有相近程度的视角晃动，原因未定，按用户要求暂时搁置；不标记为已修复。
- 本机触屏没有单独验收结果，最终发布包也未另行进行实机复测。详见 [0.6.0 发布说明](https://github.com/Jerry12228/TouchUILaunch/blob/0.6.0/docs/RELEASE_0.6.0.md)。
- 针对此前国服使用内联钩子触发踢出的问题（[#9](https://github.com/Jerry12228/TouchUILaunch/issues/9)），星布谷地现已改为在 Unity 窗口线程通过纯 IL2CPP 反射切换触屏模式、`OldInput.multiTouchEnabled` 以及 `InputSystemUIInputModule.pointerBehavior`（`AllPointersAsIs`），不再对 `GameAssembly.dll` 安装任何 MinHook 钩子。2026-12-31 国服实测已验证双指摇杆/视角并发可用且持续运行超过 1 小时未掉线，长期表现仍待持续使用观察。

## TODO

- 支持更多游戏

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
绝区零、异环、终末地、明日方舟、星布谷地、蓝色星原和无限暖暖路径均使用 `TouchUILaunch.dll`；

异环直接登录需外置登录，位于 `nte-login-host/` ，使用以下命令构建。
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
- [azur-promilia-touch-launcher](https://github.com/tignioj/azur-promilia-touch-launcher)：参考其蓝色星原 Android UI 启动参数与 DXT5 图集对齐补丁。上游仓库未声明许可证。
- [endfield-touch-patch](https://github.com/orangetooth/endfield-touch-patch)（[MIT](https://github.com/orangetooth/endfield-touch-patch/blob/55a4553a126da4efc29623d03f47e881e4f1fd0e/LICENSE)）：参考其终末地触摸与鼠标共用 UI 指针状态所导致问题的分析及修复思路。

## 协议

EF 参考关系、实现差异及尚未核实的许可线索见[来源审查](docs/EF_PROVENANCE.md)。以上 endfield-touch-patch 的 MIT 归属来自既有记录，本次未直接核验其固定提交和许可证；致谢不代表已完成许可合规审查。

问题与权利主张请通过 [GitHub Issues](https://github.com/Jerry12228/TouchUILaunch/issues) 提供具体文件或版本、权利依据和请求。请勿公开凭证、个人信息或无权公开的资料。处理方式及责任边界见[完整声明](DISCLAIMER.md)。

本项目采用 GNU 通用公共许可证第 3 版（仅限该版本，`GPL-3.0-only`）。完整条款见 [LICENSE](LICENSE)。

## 小星星！

<a href="https://www.star-history.com/?repos=jerry12228%2Ftouchuilaunch&type=date&legend=bottom-right">
 <picture>
   <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/chart?repos=jerry12228/touchuilaunch&type=date&theme=dark&legend=bottom-right" />
   <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/chart?repos=jerry12228/touchuilaunch&type=date&legend=bottom-right" />
   <img alt="Star History Chart" src="https://api.star-history.com/chart?repos=jerry12228/touchuilaunch&type=date&legend=bottom-right" />
 </picture>
</a>
