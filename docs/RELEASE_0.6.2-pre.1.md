# TouchUILaunch 0.6.2-pre.1

本预发布增加对已提供的**原神 GI 7.3 EXE** 的适配，保留 7.1、7.2 的发现规则。
版本采用 `0.6.2-pre.1`，标记为 Pre-release，不替换 Latest 正式版。

**7.3 的真实暂停进程指令校验、修改安装和主线程恢复已通过。由于提供的客户端不完整，
尚未验收游戏内移动 UI、实际触控和串流表现。** 本版供完整 7.3 客户端进一步验证。

## 原神改动

- 识别 7.3 的新指令形态、UI/输入字段关系及布局调用链，发现完整的 12 处修改位置。
  原有 7.1、7.2 的 11 处方案继续保留；不使用版本哈希或固定 RVA 回退。
- 更新 UI 刷新与输入切换的处理，保留状态相同时的退出、通知参数、比较标志和原始刷新路径。
- 适配两个设置页上下文的触屏文案入口，保留游戏的本地化与全局平台身份。
- 保留现有 360 DPI 基线、0.2.0 基准摇杆尺寸和原始手势 delta/pinch 参数。
- 新增搬移、字段变动、歧义与不完整证据拒绝、比较 helper 和文案分支的 CPU 执行测试，
  以及真实暂停测试子进程中的 helper 安装检查。

## 下载与选择

| 发布包 | 内容与适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.2-pre.1/TouchUILaunch-v0.6.2-pre.1-win-x64-standard.zip) | 启动器、共用 DLL、中英文 README、发布说明与许可证。适合原神、其他游戏，以及通过 `--nte-official` 或 `--nte-launcher` 启动异环。 |
| [NTE Login 异环独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.2-pre.1/TouchUILaunch-v0.6.2-pre.1-win-x64-nte-login.zip) | 标准包全部内容，另附完整自包含的异环国服／国际服独立 SDK 登录宿主、运行时及依赖许可证。 |

两个包的原生 EXE／DLL 来自同一次构建。完整解压并保持同目录；NTE Login 包还须保留
整个 `nte-login-host/`。两个包均需要完整的游戏安装，不能用 EXE/metadata 研究样本代替。
独立登录仍使用游戏目录的区域 SDK／配置，不负责更新客户端；Standard 缺少宿主时不会
自动切换官方中转方式。

## 原神启动和复测

正常退出游戏后，在解压目录运行，并替换为完整 7.3 安装中的 EXE 路径：

```powershell
.\TouchUILaunch.exe --GI --game 'C:\Games\Genshin Impact\GenshinImpact.exe' --log
```

`--log` 只启用诊断，适配不依赖该参数。日志中的 installed 和 resumed 仅表示安装及
线程恢复成功。完整客户端的复测应覆盖移动 UI、菜单点击、摇杆、镜头、瞄准、双指缩放、
同时移动／转镜头，以及实际使用的串流触摸来源。

## 既有功能和已知问题

- **GI 7.3 游戏内验收尚缺失**：用户日志已确认真实进程安装通过，但客户端不完整，
  无法进入游戏；没有可据此宣称所有界面、设备或手势均兼容的实机结果。
- **星布谷地视角晃动保留**：既有 PC 1.0.0、Moonlight／Sunshine 原生触摸开发会话确认
  UI 和输入改善；鼠标／触控拖动的相近晃动尚无已确认有效的解决方法。本版未修改 PP。
- **异环两项既有问题保留**：国服 Moonlight／Sunshine 原生触摸下，手机／ESC 菜单首次
  滑动可能失败，可松开再滑；设置列表拖动滚动距离仍过大。国际服串流和实体触屏未单独验收。
- 终末地继续使用 `--EF --game <Endfield.exe>`，可选 `--ef-launcher <Games.exe>` 指定
  已安装、签名有效的官方 GRYPHLINK 父进程；请保持 TouchUILaunch 运行至游戏退出。
  两个包均支持该路径，无须 NTE 独立登录宿主。本版不扩大原有 1.5 静态／开发会话证据至 1.7。
- 明日方舟使用 `--AK --game <Arknights.exe>`，星布谷地使用 `--PP --game <PetitPlanet.exe>`；
  既有开发会话确认结果不等同于本次最终发布包的真实游戏复测。

## 验证范围

GI 7.1、7.2、7.3 的只读样本分别通过 11、11、12 处独立地址对照，文件与模拟加载映像
生成的方案一致。7.3 的用户启动日志另确认了实际加载映像校验、安装及线程恢复。
源码及证据边界见 [GI 说明](https://github.com/Jerry12228/TouchUILaunch/blob/0.6.2-pre.1/docs/GI_TOUCH.md#73-revised-instruction-shape)。

默认 CTest、CLI、生成文件和内存边界检查，以及两个包的归档／解压检查按发布规范执行。
NTE Login 包另检查离线 SDK 集成、资源和托管宿主中转。最终构建来源、实际验证结果、
跳过项与完整源码提交以 `release.json` 为准；附件摘要见 `SHA256SUMS.txt`。
没有对最终发布包另行启动真实游戏；外部 ZZZ／SR 样本未在本次重跑。

## English

This prerelease adapts the supplied Genshin Impact 7.3 executable while retaining
7.1/7.2 discovery. It updates the UI/input instruction shapes and both localized
touchscreen captions, preserving the existing DPI baseline, joystick size and
gesture parameters. No version hash or fixed-address fallback selects runtime behavior.

All 12 sites passed static and simulated-loaded checks. A user launch additionally
confirmed actual suspended-process discovery, patch installation and main-thread
resume. The provided client is incomplete, so visible mobile UI, real touch and
streaming behavior remain unverified. This is a prerelease, not the Latest stable release.

Choose Standard for GI, other games or official-launcher NTE. Choose NTE Login
for independent CN/Global NTE login and retain the entire self-contained host.
Existing PP camera wobble and NTE first-swipe/settings-scroll issues remain.
Both editions share identical native binaries. See `release.json` for validation
and `SHA256SUMS.txt` for checksums.
