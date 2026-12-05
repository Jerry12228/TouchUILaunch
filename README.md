# TouchUILaunch

[English](README.md) | [简体中文](README.zh-CN.md)

This project enables touch UI support for several PC games.

## Supported games

- Genshin Impact
- Honkai: Star Rail
- Zenless Zone Zero
- Wuthering Waves
- Neverness to Everness (NTE)
- Arknights: Endfield
- Arknights
- Petit Planet (experimental source build; touch UI verified, input correction under test)

## Usage

1. Download a package from [Releases](https://github.com/Jerry12228/TouchUILaunch/releases), choosing the edition that matches how you want to launch NTE. The two release packages use these names; replace `<version>` with the release version number without its leading `v`:

   | Package | Release archive name | Contents and when to choose it |
   | --- | --- | --- |
   | **Standard** | `TouchUILaunch-v<version>-win-x64-standard.zip` | Includes `TouchUILaunch.exe`, the shared `TouchUILaunch.dll`, and license notices. Choose this for Genshin Impact, Honkai: Star Rail, ZZZ, Wuthering Waves, Endfield, Arknights, or NTE through the official launcher using `--nte-official`. Does not include `nte-login-host/`. |
   | **NTE Login** | `TouchUILaunch-v<version>-win-x64-nte-login.zip` | Includes everything in Standard plus the complete `nte-login-host/` directory, its runtime/dependencies, and their license notices. Choose this for independent CN/Global NTE login without starting an official launcher process. It also supports every Standard use case. |

   **Selection:** if you want NTE's default independent login, choose **NTE Login**. If you only need the other games, or prefer NTE's official launcher, choose **Standard**. Standard users must select the official NTE route with `--nte-official` or an explicit `--nte-launcher` path; omitting the login host does not automatically switch launch modes. Both packages still require an installed game; NTE independent login also uses SDK/configuration files from that installation.

   Extract the complete package. Keep `TouchUILaunch.exe` and `TouchUILaunch.dll` together, and retain `nte-login-host/` when using NTE Login. For source builds, see [Build](#build).

2. Run one of the commands below from that directory, replacing the sample path with the path to your game's executable.

### Parameters

The parameters are divided into four categories: **game selection, game path, game-specific options, and other options**.

1. **Game selection (required):**
   - Genshin Impact: `--GI`
   - Honkai: Star Rail: `--SR`
   - Zenless Zone Zero: `--ZZZ`
   - Wuthering Waves: `--WW`
   - Neverness to Everness: `--NTE`
   - Arknights: Endfield: `--EF`
   - Arknights: `--AK`
   - Petit Planet (experimental): `--PP`

2. **Game path (required):**

   Use `--game` to specify the path to the game executable, for example:

   ```sh
   --game 'path/to/your/game/xxxx.exe'
   ```

3. **Game-specific options:**

   NTE:

   | Option | Required | Description | Value |
   | --- | --- | --- | --- |
   | `--nte-region <region>` | No | Select the NTE client region to launch | `CN` or `Global` |
   | `--nte-official` | No | Use the official launcher to start the game. Run this launcher first, then start the game from the official launcher while this launcher is waiting. | None |
   | `--nte-launcher <path-to-exe>` | No | Specify the official launcher path when it cannot be found automatically in official relay mode | String |

   Endfield:

   | Option | Required | Description | Value |
   | --- | --- | --- | --- |
   | `--ef-launcher <path-to-Games.exe>` | No | Specify the Endfield launcher path | String |

4. **Other options:**

   | Option | Required | Description | Value |
   | --- | --- | --- | --- |
   | `--log` | No | Enable console logging; otherwise, the launcher is silent | None |
   | `--extra '<arguments>'` | No | Append one raw string of launch arguments when starting the game | String |

Examples:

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

### Notes

1. Exit the selected game before launching; for NTE, also exit the official launcher.
2. Logs are stored in the `logs/` directory beside the launcher. For NTE, `--log` also records a bounded input diagnostic trace for touch/drag troubleshooting.
3. If only one NTE region is installed, the client can be detected automatically; `--nte-region` is not required.
4. Official NTE mode cannot be combined with `--nte-region`.
5. Endfield launch depends on the official launcher. It is detected automatically when possible; if it cannot be found, specify it with `--ef-launcher <Games.exe>`. Keep TouchUILaunch running until the game exits. 

### Petit Planet experiment

Build this branch and use `--PP --game <PetitPlanet.exe> --log` with the complete installed client. The payload requests the game's TouchScreen mode, guards later device switches and selects touch UI prefabs. Touch UI selection is user-confirmed for 1.0.0. The independent-pointer/virtual-feedback preview improved simultaneous joystick/camera operation and touch dragging. Residual camera wobble now appears similar with mouse and touch; further investigation is deferred at the user's request. Local touchscreen acceptance remains separate. See [PP internals](docs/PP_INTERNALS.md) for evidence and manual checks. This path is not a claim about existing release packages.

### NTE known issues

- The first touch swipe each time the phone/ESC menu opens still fails. Release and swipe again to page; closing and reopening the menu resets the issue.
- While dragging the settings list, it still scrolls farther than the finger moves.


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
ZZZ, NTE, Endfield and Arknights use `TouchUILaunch.dll`.

NTE direct login also requires the separate `nte-login-host/` directory.
Build it with:
```powershell
.\scripts\full.ps1 -NteLoginHost
```

This additionally requires the .NET 10 SDK and restores pinned Avalonia packages.
Keep `dist/nte-login-host/` and the packaged license notices when distributing.
See [development instructions](docs/DEVELOPMENT.md#optional-nte-login-host).

## Acknowledgments

- [HDE64](https://github.com/TsudaKageyu/minhook/tree/8af6b4acae5a9388fd742b56fa79ece89d96f823/src/hde) ([BSD-2-Clause](https://github.com/TsudaKageyu/minhook/blob/8af6b4acae5a9388fd742b56fa79ece89d96f823/LICENSE.txt)): x64 instruction decoding, pattern search, and instruction analysis.
- [Genshin_StarRail_fps_unlocker](https://github.com/winTEuser/Genshin_StarRail_fps_unlocker) ([MIT](https://github.com/winTEuser/Genshin_StarRail_fps_unlocker/blob/main/LICENSE)): legacy Genshin Impact code and the current Honkai: Star Rail UI signatures and execution logic.
- [MinHook](https://github.com/TsudaKageyu/minhook) ([BSD-2-Clause](https://github.com/TsudaKageyu/minhook/blob/v1.3.4/LICENSE.txt)): native function hooks for NTE, Endfield, and Arknights.
- [Hi3Helper.Plugin.NTE](https://github.com/maxinglo/Hi3Helper.Plugin.NTE) ([MIT](https://github.com/maxinglo/Hi3Helper.Plugin.NTE/blob/79863eeb2daa04d7558c54e2e6dc9a733102217e/LICENSE)): adapted independent NTE login host and regional SDK login flow.
- [Better-Endfield](https://github.com/Dr-hydra/Better-Endfield) ([AGPL-3.0-only](https://github.com/Dr-hydra/Better-Endfield/blob/c33ec5e48742d4d543e8a4edc3607b98a0409a43/LICENSE)): reference for Endfield mobile UI switching, official-launcher parent process design, and UI pointer handling.
- [endfield-touch-patch](https://github.com/orangetooth/endfield-touch-patch) ([MIT](https://github.com/orangetooth/endfield-touch-patch/blob/55a4553a126da4efc29623d03f47e881e4f1fd0e/LICENSE)): reference and repair approach for issues caused by shared Endfield touch and mouse UI pointer state.

## License

**If the relevant company wants to remove this Repo, please submit the issue or contact me.**

This project is licensed under GNU General Public License version 3 only (`GPL-3.0-only`). See [LICENSE](LICENSE) for the complete terms.
Endfield research references and credits are recorded in
[third-party notices](docs/THIRD-PARTY-NOTICES.txt) and
[EF internals](docs/EF_INTERNALS.md#reference-and-sample-evidence).
