# EF 来源审查记录

审查日期：2026-12-17。范围为源码、提交记录和已有研究材料的静态审查；未运行游戏、IDA 或上游程序。
本记录不认证合法性、独创性或许可合规，也不将接触上游后的实现描述为洁净室开发。

## 基准与方法

| 对象 | 固定基准与范围 |
| --- | --- |
| 本项目 | 审查起点 `e3b2d41c6a33fc7734faccb98abf53748996c2af`；当前 `games/ef` 下 6 个头文件、1 个源文件、3 个测试文件。审查时这些文件没有工作区改动 |
| EF 首次引入 | `7d6290caf521c761b069be2c3e14fef54d1f0a36`，2026-11-28 |
| 按钮布局引入 | `e006f8d6cc62836d6f5f646edaf9e1e4e778793d`，2026-12-05 |
| Better-Endfield | `c33ec5e48742d4d543e8a4edc3607b98a0409a43`；本地参考仓库 HEAD 与此一致，工作树干净；根许可证为 AGPLv3，项目已有归属记录为 AGPL-3.0-only |
| endfield-touch-patch | 现有记录指向 `55a4553a126da4efc29623d03f47e881e4f1fd0e`；本地 `refs/source` 未找到独立检出。仅核实到 Better-Endfield 的注释和说明对该提交的归因，未直接完成该项目代码或 MIT 许可核验 |
| 按钮布局资源线索 | 研究记录指向 EndfieldData `3ac2c39c0b9ceafd6d8d656b34b0ba62b988195b`；既有 `public-reference.json` 记录 URL 与 SHA-256。其资源与本地 1.5 的对应关系原记录即为未知，本次不升级其证据等级 |

人工重点比较的上游路径为 `native/modules/ui/module.cpp`、`touch_pointer_policy.cpp`、
`native/loaders/shared/official_launcher.cpp`、`native/shared/host/dynamic_resolver.cpp`、
`native/tests/ui/touch_pointer_policy_tests.cpp` 及 `native/tests/official_launcher_tests.cpp`。
对本项目 EF 三个测试文件核查了元数据夹具、状态与异常分支、窗口线程、路由模型和按钮规则作用域的设计。
并阅读上游的 `docs/ui/MOBILE_UI_REVERSING.md` 和 `TOUCH_POINTER_REUSE_FIX.md`，核对已有研究的来源映射。

文本辅助检查对本项目 10 个 EF `.hpp/.cpp` 文件与上游 native 目录 256 个 `.cpp/.h/.hpp` 文件
（排除名为 `third_party` 的路径组件）比较去首尾空白后至少 40 字符的相同行；另对上述 UI、
指针、父进程和指针测试四个文件筛选至少 35 字符的字符串，使用 Python `SequenceMatcher`
比率 ≥ 0.60 查找近似文字。它不是语法树比较，不能识别所有改写，也不输出“原创百分比”。

相同行仅命中创建目录的普通标准库调用（一行、三个上游位置）；近似字符串命中指针诊断和
“无法读取官方启动器”的普通错误提示。未命中不等于没有复制；人工审查发现的测试模型相近性
不会被这个阈值充分体现，必须单独记录。

## 来源映射和差异

| 能力 | 可核实参考及共同事实 | 本项目实现与上游差异 | 本次结论 |
| --- | --- | --- | --- |
| 输入模式与事件刷新 | 上游 `PumpInputType`、`DetourChangeInputType` 说明调用 `DeviceInfo.ChangeInputType` 并读回真实状态；本项目沿用了这条研究结论。程序集、字段、枚举及 IL2CPP API 名称属于共同接口事实 | 本项目 `ef_runtime.hpp` 直接枚举并验证方法、类型与字段，动态读取 Touch 值，等待 provider/notification；`payload.cpp` 通过窗口定时器调度。上游使用 Host ABI、配置代数、托管装箱、恢复状态及 UI 回调调度。本项目也有 250ms 节流、重入保护和原调用后读回的共同策略 | 确认参考了研究和行为策略；本次未发现直接复制较长实现或注释的证据，不能据此证明完全独立创作 |
| 官方父进程 | 上游 `official_launcher.cpp` 与本项目 `ef_parent.hpp` 都寻找、验证并创建官方 Games.exe，使用 Windows 父进程属性启动子进程 | 本项目验证 x64 PE、WinVerifyTrust 与 GRYPHLINK 产品名，解析版本目录，用已有 Child/Job 生命周期及共用进程层启动。上游另有输入路径解析、控制台/Steam 处理与绕开 overlay hook 的创建路径；这些没有进入 EF 实现 | 共同 API、名称、验证顺序和目的不足以单独认定代码复制；本次未发现直接复用较长表达的证据 |
| 独立指针状态 | 两者都解析 `m_PointerBehavior` / `AllPointersAsIs`，在 `GetPointerStateIndexFor` 与 `Process` 原调用前应用策略 | 上游使用 Host 字段偏移、memcpy、互斥锁、跨帧对象表、GC handle 和关闭恢复；本项目使用 IL2CPP 实例字段 API、当前调用实例、写后读回、故障后透传、进程期回调与 MinHook 所有权 | 研究依赖已确认；接入点、控制流程和诊断措辞相近，受保护表达是否被改写复用仍不足以判断，见 P1 |
| 指针测试 | 两者用简化的指针到按下状态映射复现鼠标事件清空旧记录，使用 11/22/33 作为两根手指和鼠标的模拟指针值，测试手指抬起后鼠标事件及第二实例 | 上游直接调用静态 detour、模拟 Host 和固定枚举，验证 GC roots 与热关闭恢复；本项目使用动态元数据夹具、实际 MinHook、非固定枚举 17/9，增加类型/签名拒绝、字段失败与冲突所有权检查 | 共同模型、标签和事件序列的组合比通用 API 名更值得追溯；不能将有差异视为已经排除测试改编，见 P1 |
| 按钮布局 | 本地 1.5 研究和 EndfieldData 设置表/Lua 线索揭示目标设置 ID 与平台条件 | 本项目只在目标设置和真实 Touch 的窗口线程作用域内替换成功的 UserPlatform 查询结果；不修改真实平台。上游 UI 模块检索未找到这三个方法组成的对应方案，其平台 getter 路径较宽。测试覆盖嵌套作用域、原规则失败、异常、写屏障和冲突 | 对本次固定上游的比较未发现对应实现的直接复用证据；不能推断该能力不存在于上游所有历史或其他模块，资源权利问题见 P3 |

## 未决事项与整改要求

### P1：指针实现文字与测试模型的来源关系尚未厘清

具体位置：本项目 `games/ef/include/ef_pointer.hpp:91` 的应用诊断，与上游
`native/modules/ui/touch_pointer_policy.cpp:116` 措辞接近；本项目
`games/ef/tests/ef_pointer_tests.cpp` 的 `route_original` / `routing_tests` 与上游
`native/tests/ui/touch_pointer_policy_tests.cpp` 的映射模型、11/22/33 标签和手势序列相近。
这不是已经认定 AGPL 受保护表达复制的结论，也不能用总体文本相似度较低排除改编。

需要补充：引入提交前后的工作记录、原始草稿或可核实的实现来源，说明诊断和夹具设计是否
由上游改编；仅有当前提交和“无上游文件导入”的说明不足以还原创作过程。
若确认受保护表达被改编，应定位对应实现、测试及受影响版本，补齐原作者归属、修改说明、
适用许可与对应源码义务，核对 AGPL 第 4—6、13 条和本项目 GPL 第 13 条的组合条件；
若要保持原有许可边界，则需另行制定真正可证明来源的替换方案。本轮不重写、不改许可，
也不删除这项证据或将其标为已解决。

### P2：endfield-touch-patch 仅有间接核验

上游文件头和修复说明明确归因该项目固定提交；本项目现有致谢还标注 MIT。
由于缺少本地检出，本次未验证其许可证正文、补丁实现或授权链，不能给出“已完成代码比较”结论。
后续需取得固定提交和许可证快照、记录哈希，核对实际使用了思路、文字还是实现；如存在
MIT 内容复用，保留原版权和许可；仅写项目名称不能代替这些义务。

### P3：客户端和公开资源的权利来源仍有边界

按钮布局研究包含客户端伪代码以及公开资源的引用记录；公开可获取和存在哈希不能证明
再分发授权。本次只核查既有说明及来源清单，未审计全部资源或伪代码的权属和分发范围。
继续保持客户端、完整资源、Dump 与 SDK 不进入产品包；未来公开更多研究材料之前，应另行
核查样本取得方式、保密义务、必要引用范围和第三方权利。不修改、删除既有历史证据。

## 重现入口与限制

在外层研究工作区执行 `python research/ef/tools/audit_ef_provenance.py`，输出到本地忽略的
`research/ef/generated/provenance-2026-12-17/text-comparison.json`，包含双方 HEAD、各比较文件
SHA-256、阈值和命中位置。该脚本读取当时工作树，不检出提交；重现本次结果须先核对上表
基准及 EF 文件状态。算法只产生辅助线索，表中人工结论必须结合对应固定源码阅读。
独立 native 克隆无需外层参考仓库即可构建；本地扫描数据不是产品或普通发布包的依赖。

没有运行游戏、重新反编译或验证反作弊行为；未穷尽上游历史、未找到的参考仓库、开发者
私人工作记录或其他第三方来源。本次不把现有署名、仓库开源或免责声明当成厂商授权、
完整许可履约或开发者免责证明。后续维护见 [维护说明](LEGAL_MAINTENANCE.md)。

## 本轮交付验证（2026-12-17）

- CMake 在现有 `build/windows-x64-release` 重新配置成功。使用既有 Release 二进制安装到外层忽略的临时目录，两个 README、DISCLAIMER、LICENSE 和第三方声明均已安装且与当前源码 SHA-256 相同；未重新编译或据此声明二进制对应当前未提交源码。
- `scripts/verify-package-notices.ps1` 可独立只读运行，且已接入现有 `scripts/test.ps1`。五个必需文档逐一缺失、过期免责声明、以目录替代声明共七项拒绝场景通过；两个 PowerShell 脚本解析通过。无需运行完整游戏功能测试。
- 新文档相对文件链接存在性检查通过；两个 README 的前置告知均链接仓库／安装根目录的 DISCLAIMER。维护者及来源审查文档属于源码文档，不随普通产品包安装。
- 在 `native/dist`、外层 `releases` 及 `workspace/build` 中没有找到现行 Standard／NTE Login 成品 ZIP。只读查看到的旧 `workspace/build/open-source-build/Release/Release.zip`（2 个成员）和 `releases/0.2.0/Release.tar.gz`（7 个成员）均不含新声明或独立登录宿主，未改动它们。
- 两种后续发布共用新的 CMake 安装规则，NTE 宿主步骤只追加宿主及其许可证；本次未生成两种正式 ZIP、未构建 NTE 宿主或验收其完整成品。安装规则验证不能代替成品包验收。
- 来源扫描为 10 个本项目文件与 256 个上游文件，命中 3 个普通相同行位置及 2 个相近字符串；数值仅辅助定位，P1/P2/P3 均未因文本检查通过而消除。
