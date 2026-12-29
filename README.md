# TouchUILaunch

[English](README.md) | [简体中文](README.zh-CN.md)

This project enables touch UI in various PC games for streaming with Moonlight + Sunlight or playing on a native touchscreen.

> **Before use, read the [Risk Notice and Disclaimer](DISCLAIMER.md).** This is an independent third-party tool. Some modules load DLLs, install hooks or modify game runtime state; independent NTE login uses the installed SDK. Use may violate game agreements and cause account restrictions or bans, crashes, and loss of data or progress. Passing tests do not guarantee account safety or future compatibility. The tool is provided as is, without warranty to the extent permitted by applicable law.

The risk notices cover all past, current and future versions, source/self-built versions, and all distribution forms and components. For any version, check the agreements and rules legally applicable to the games, regions, channels, accounts and services actually used at that time; an older version is not an exemption. See [Scope and version coverage](DISCLAIMER.md#scope-and-version-coverage) for liability limitations and existing rights and obligations.

## Supported games

- [Genshin Impact](#genshin-impact)
- [Honkai: Star Rail](#honkai-star-rail)
- [Zenless Zone Zero](#zenless-zone-zero)
- [Wuthering Waves](#wuthering-waves)
- [Neverness to Everness (NTE)](#neverness-to-everness-nte)
- [Arknights: Endfield](#arknights-endfield)
- [Arknights](#arknights)
- [Petit Planet](#petit-planet)
- [Azur Promilia](#azur-promilia)

## Usage

### Download

Download a package from [Releases](https://github.com/Jerry12228/TouchUILaunch/releases), choosing the edition that matches how you want to launch NTE. The two release packages use these names; replace `<version>` with the release version number without its leading `v`:

   | Package | Release archive name | Contents and when to choose it |
   | --- | --- | --- |
   | **Standard** | `TouchUILaunch-v<version>-win-x64-standard.zip` | Includes `TouchUILaunch.exe`, the shared `TouchUILaunch.dll`, and license notices. Choose this for Genshin Impact, Honkai: Star Rail, ZZZ, Wuthering Waves, Endfield, Arknights, Petit Planet, Azur Promilia, or NTE through the official launcher using `--nte-official`. Does not include `nte-login-host/`. |
   | **NTE Login** | `TouchUILaunch-v<version>-win-x64-nte-login.zip` | Includes everything in Standard plus the complete `nte-login-host/` directory, its runtime/dependencies, and their license notices. Choose this for independent CN/Global NTE login without starting an official launcher process. It also supports every Standard use case. |

   **Selection:** if you want NTE's default independent login, choose **NTE Login**. If you only need the other games, or prefer NTE's official launcher, choose **Standard**. Standard users must select the official NTE route with `--nte-official` or an explicit `--nte-launcher` path; omitting the login host does not automatically switch launch modes. Both packages still require an installed game; NTE independent login also uses SDK/configuration files from that installation.

   Extract the complete package. Keep `TouchUILaunch.exe` and `TouchUILaunch.dll` together, and retain `nte-login-host/` when using NTE Login. For source builds, see [Build](#build).

Run the command for your game from the extracted package directory, replacing the sample path with the path to your game's executable.

### Genshin Impact

The supplied 7.1–7.3 `GenshinImpact.exe` files and CN 7.3 `YuanShen.exe` pass
static adaptation checks with the current source. Release 0.6.2 cannot discover
the CN 7.3 build; use 0.6.3 or later. The user confirmed CN 7.3 live testing
passed on 2026-12-16. See [GI validation](docs/GI_TOUCH.md) for the recorded
scope and the earlier client acceptance.

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--GI` | Yes | Select Genshin Impact | None |
| `--game '<path-to-Genshin-exe>'` | Yes | Specify the game executable path | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Examples:

```powershell
.\TouchUILaunch.exe --GI --game "path_to_root\GenshinImpact.exe"
.\TouchUILaunch.exe --GI --game "path_to_root\GenshinImpact.exe" --extra '-screen-width 1920 -screen-height 1080'
```

### Honkai: Star Rail

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--SR` | Yes | Select Honkai: Star Rail | None |
| `--game '<path-to-StarRail-exe>'` | Yes | Specify the game executable path | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Example:

```powershell
.\TouchUILaunch.exe --SR --game "path_to_root\StarRail.exe"
```

### Zenless Zone Zero

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--ZZZ` | Yes | Select Zenless Zone Zero | None |
| `--game '<path-to-ZZZ-exe>'` | No (recommended) | Specify the game executable path; if omitted, the launcher checks only a limited set of relative directories | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Example:

```powershell
.\TouchUILaunch.exe --ZZZ --game "path_to_root\ZenlessZoneZero.exe"
```

### Wuthering Waves

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--WW` | Yes | Select Wuthering Waves | None |
| `--game '<path-to-Wuthering-Waves-exe>'` | Yes | Specify the game executable path | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Example:

```powershell
.\TouchUILaunch.exe --WW --game "path_to_root\Client\Binaries\Win64\Client-Win64-Shipping.exe"
```

### Neverness to Everness (NTE)

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--NTE` | Yes | Select Neverness to Everness | None |
| `--game '<path-to-NTE-exe>'` | Yes | Specify the game executable path | String |
| `--nte-region <region>` | No | Select the NTE client region to launch | `CN` or `Global` |
| `--nte-official` | No | Use the official launcher to start the game. Run this launcher first, then start the game from the official launcher while this launcher is waiting. | None |
| `--nte-launcher <path-to-exe>` | No | Specify the official launcher path when it cannot be found automatically in official relay mode | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Examples:

```powershell
.\TouchUILaunch.exe --NTE --nte-region CN --game "path_to_cn_root\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe" --log
.\TouchUILaunch.exe --NTE --nte-official --game "path_to_root\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe" --log
```

For an HD installation, select `path_to_root\hd\Client\...\HTGame.exe`.
The regional SDK can remain in `path_to_root\NTELauncher`; the selected client
is preserved. Independent login reads the resource version for the selected
edition only. If multiple editions are installed, check the exact client with
`nte-login-host\Nte.LoginHost.exe --verify-installation <root> CN --game-executable <absolute HTGame.exe>`.
Use `Global` for the international client. This check runs offline. Use
`--nte-official` with an unverified SDK; omit `--nte-region` in that mode.
CN official mode selects the installed `NTELauncher.exe` bootstrap when present
and keeps the bridge through its regional updater and game launcher.
If phone paging discovery is unsupported, startup retains native paging and
logs the reason. Visible UI and character skills still require in-game testing.
CN 1.6.6 HD official-relay startup, mobile UI and basic touch were user-confirmed
on 2026-12-23. The [issue #8 reporter](https://github.com/Jerry12228/TouchUILaunch/issues/8#issuecomment-8104313358)
confirmed Nitsa's independent touch button and repeated swings in the r4 test kit.
The [r5 test kit](docs/NTE_INTERNALS.md#nitsa-swing-hud) also hides the redundant
L Shift prompt on supported layouts and removes special keyboard handling.
The [issue #8 reporter](https://github.com/Jerry12228/TouchUILaunch/issues/8#issuecomment-8161074685)
later confirmed the r5 kit on 2026-12-28: the HP-side L Shift icon stayed
hidden, both HUD corrections installed, and swing press/release counts stayed
paired, with no error or crash reported. Ordinary NTE startup applies the
same correction on supported layouts. If the button cannot be identified,
the original character HUD stays in place and touch initialization continues.
Paging discovery also recognizes the separate widget constructor in the CN
1.6.6 capture. Swipes work after retrying, but the first swipe after each menu
open still fails; that defect is deferred.

### Arknights: Endfield

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--EF` | Yes | Select Arknights: Endfield | None |
| `--game '<path-to-Endfield-exe>'` | Yes | Specify the game executable path | String |
| `--ef-launcher <path-to-Games.exe>` | No | Specify the official Endfield launcher path (Games.exe); detected automatically by default, but required if detection fails | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Examples:

```powershell
.\TouchUILaunch.exe --EF --game "path_to_root\Endfield.exe" --log
.\TouchUILaunch.exe --EF --game "path_to_root\Endfield.exe" --ef-launcher "path_to_launcher\Games.exe" --log
```

### Arknights

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--AK` | Yes | Select Arknights | None |
| `--game '<path-to-Arknights-exe>'` | Yes | Specify the game executable path | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Example:

```powershell
.\TouchUILaunch.exe --AK --game "path_to_root\Arknights.exe" --log
```

### Petit Planet

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--PP` | Yes | Select Petit Planet | None |
| `--game '<path-to-Petit-Planet-exe>'` | Yes | Specify the game executable path | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Example:

```powershell
.\TouchUILaunch.exe --PP --game "path_to_root\PetitPlanet.exe" --log
```

### Azur Promilia

| Option | Required | Description | Value |
| --- | --- | --- | --- |
| `--AP` | Yes | Select Azur Promilia | None |
| `--game '<path-to-AzurPromilia-exe>'` | Yes | Specify the game executable path | String |
| `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
| `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

```powershell
.\TouchUILaunch.exe --AP --game "path_to_root\AzurPromilia.exe" --log
```

### Notes

1. Exit the selected game before launching; for NTE, also exit the official launcher.
2. Logs are stored in the `logs/` directory beside the launcher. For NTE, `--log` also records a bounded input diagnostic trace for touch/drag troubleshooting.
3. If only one NTE region is installed, the client can be detected automatically; `--nte-region` is not required.
4. Official NTE mode cannot be combined with `--nte-region`.

### NTE known issues

- The first touch swipe each time the phone/ESC menu opens still fails. Release and swipe again to page; closing and reopening the menu resets the issue.
- While dragging the settings list, it still scrolls farther than the finger moves.

### Petit Planet known issues and acceptance

- The user confirmed touch UI selection for PC 1.0.0 and improved simultaneous joystick/camera operation and dragging with Moonlight/Sunshine native touch.
- Residual camera wobble currently appears similar with mouse and touch. Its cause is unresolved and investigation is deferred at the user's request.
- Local touchscreen hardware and the final release packages have not received separate live-game acceptance. See the [0.6.0 release notes](https://github.com/Jerry12228/TouchUILaunch/blob/0.6.0/docs/RELEASE_0.6.0.md).

## TODO

- Support more games

One dream: to someday be capable of maintaining this project myself (an agriculture student's fantasy).

## Build

### Requirements

- Windows x64
- Visual Studio 2022 with the **Desktop development with C++** workload, including MASM x64
- CMake 3.24 or later

From the repository root, run:

```powershell
.\scripts\build.ps1
```

This script packages one launcher executable and one shared payload DLL.
ZZZ, NTE, Endfield, Arknights, Petit Planet and default AP use `TouchUILaunch.dll`.

NTE direct login also requires an external login host in `nte-login-host/`.
Build it with:
```powershell
.\scripts\full.ps1 -NteLoginHost
```

This additionally requires the .NET 10 SDK and restores pinned Avalonia packages.
Keep `dist/nte-login-host/` and the packaged license notices when distributing.
See [development instructions](docs/DEVELOPMENT.md#optional-nte-login-host).

## Credits

- [HDE64](https://github.com/TsudaKageyu/minhook/tree/8af6b4acae5a9388fd742b56fa79ece89d96f823/src/hde) ([BSD-2-Clause](https://github.com/TsudaKageyu/minhook/blob/8af6b4acae5a9388fd742b56fa79ece89d96f823/LICENSE.txt)): x64 instruction decoding, pattern search, and instruction analysis.
- [Genshin_StarRail_fps_unlocker](https://github.com/winTEuser/Genshin_StarRail_fps_unlocker) ([MIT](https://github.com/winTEuser/Genshin_StarRail_fps_unlocker/blob/main/LICENSE)): legacy Genshin Impact code and the current Honkai: Star Rail UI signatures and execution logic.
- [MinHook](https://github.com/TsudaKageyu/minhook) ([BSD-2-Clause](https://github.com/TsudaKageyu/minhook/blob/v1.3.4/LICENSE.txt)): native function hooks for NTE, Endfield, Arknights, and Petit Planet.
- [Hi3Helper.Plugin.NTE](https://github.com/maxinglo/Hi3Helper.Plugin.NTE) ([MIT](https://github.com/maxinglo/Hi3Helper.Plugin.NTE/blob/79863eeb2daa04d7558c54e2e6dc9a733102217e/LICENSE)): adapted independent NTE login host and regional SDK login flow.
- [Better-Endfield](https://github.com/Dr-hydra/Better-Endfield) ([AGPL-3.0-only](https://github.com/Dr-hydra/Better-Endfield/blob/c33ec5e48742d4d543e8a4edc3607b98a0409a43/LICENSE)): reference for Endfield mobile UI switching, official-launcher parent process design, and UI pointer handling.
- [azur-promilia-touch-launcher](https://github.com/tignioj/azur-promilia-touch-launcher): reference for Azur Promilia Android UI launch arguments and the DXT5 atlas alignment patch. The upstream repository declares no license.
- [endfield-touch-patch](https://github.com/orangetooth/endfield-touch-patch) ([MIT](https://github.com/orangetooth/endfield-touch-patch/blob/55a4553a126da4efc29623d03f47e881e4f1fd0e/LICENSE)): reference and repair approach for issues caused by shared Endfield touch and mouse UI pointer state.

## License

See the [EF provenance review](docs/EF_PROVENANCE.md) for references, implementation differences and unresolved license questions. The MIT attribution for endfield-touch-patch above comes from existing records; its pinned source and license were not directly verified in this review. Credits do not certify license compliance.

Report issues and rights claims through [GitHub Issues](https://github.com/Jerry12228/TouchUILaunch/issues), identifying the specific files or release, supporting rights and requested action. Do not disclose credentials, personal information or material you are not entitled to publish. See the [full notice](DISCLAIMER.md) for the process and liability boundaries.

This project is licensed under GNU General Public License version 3 only (`GPL-3.0-only`). See [LICENSE](LICENSE) for the complete terms.
Endfield research references and credits are recorded in
[third-party notices](docs/THIRD-PARTY-NOTICES.txt) and
[EF internals](docs/EF_INTERNALS.md#reference-and-sample-evidence).

## Star History

<a href="https://www.star-history.com/?repos=jerry12228%2Ftouchuilaunch&type=date&legend=bottom-right">
 <picture>
   <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/chart?repos=jerry12228/touchuilaunch&type=date&theme=dark&legend=bottom-right" />
   <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/chart?repos=jerry12228/touchuilaunch&type=date&legend=bottom-right" />
   <img alt="Star History Chart" src="https://api.star-history.com/chart?repos=jerry12228/touchuilaunch&type=date&legend=bottom-right" />
 </picture>
</a>
