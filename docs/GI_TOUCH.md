# GI mobile UI and joystick setup

The active GI path uses [gi_touch.hpp](../games/gi/include/gi_touch.hpp),
[signature discovery](../games/gi/include/gi_touch_plan.hpp), and
[joystick helper](../games/gi/include/gi_joystick_code.hpp). It keeps Mobile UI
and TouchScreen input, including the touchscreen settings caption, for the
owned game session. Restarting normally restores the game's default behavior.

The left joystick's diameter and usable travel match release 0.2.0.
Single-finger displacement, two-finger displacement, and pinch increments are
left to the game's original gesture producers. No additional speed multiplier
is installed. Absolute touch positions, start positions, finger IDs/counts,
phases, timing, and pinch distance are also preserved. The shared 360 DPI
baseline already present in 0.2.0 remains in place for joystick sizing.
The game's existing Unity touch input path remains responsible for delivery.

## Discovery and compatibility

The original 0.2.0 work was independently derived from metadata and the EXE;
its historical evidence remains in [GI_TOUCH_71.md](GI_TOUCH_71.md).
Current discovery follows the retained
[legacy resolver](../games/gi/include/mobile_resolver.hpp)'s approach of masked
instruction candidates plus decoded relationships.
It does not call the old GI initializer or install its stubs.

Current structural matching details and validation are in
[Cross-version relationship discovery](#cross-version-relationship-discovery).
The version sections below preserve the input differences and release history.

Production has no GI file hash allowlist, build-specific RVA table, or fixed
object field offsets. It scans executable, nonwritable PE sections and requires
one validated match for every required instruction window: eleven in the
original compiler shape, twelve in the revised shape inspected in 7.3. Encoded
addresses and object displacements are masked, then decoded. UI initializer
and setter fields must agree; input transition and setter fields must agree.
The initializer and refreshing setter must call the same layout calculator,
store its result in the same separate field, and that calculator must read the
UI-mode field. The leaf setter must lie inside the code interval spanned by
this calculator and the three discovered UI entry points. This uses GI's
observed per-type function clustering, not a fixed RVA, byte-distance limit,
or whichever candidate appears first. An identical same-field setter outside
that interval is ignored; multiple candidates inside it are rejected.
Gesture producers are neither discovery requirements nor patch targets.
Branch destinations used by the DPI and caption
changes, the 360.0f fallback, executable call targets, and data references are
also checked. Patch bounds and overlaps are validated before any write.

Offsets within matched instruction sequences describe instruction boundaries,
not locations in a particular EXE. Register use, opcodes, field relationships,
and relevant enum semantics must still match the analyzed code shape. A version
that moves these routines, relocates their operands, or moves supported fields
can be discovered automatically. The leaf check additionally requires the
observed UI method clustering: it cannot establish type ownership from the seven-byte leaf alone. A build
that interleaves unrelated same-field leaves in that interval or moves the UI
leaf outside it needs renewed analysis. A changed compiler/code shape or ambiguous
match is rejected; there is no fixed-address fallback. This is not a promise
of compatibility with every future build or runtime hotfix.

The supplied 7.1, 7.2 and 7.3 EXEs have been checked as real files. Their
locations are compared with independent IDA oracles in
[original test evidence](../games/gi/tests/gi_pattern_fixture.hpp) and
[7.3 test evidence](../games/gi/tests/gi_revised_fixture.hpp) and
[CN 7.3 evidence](../games/gi/tests/gi_captured_fixture.hpp). The default tests
relocate and reorder the UI component, move UI/input/layout/joystick fields,
exercise the loaded-image reader, reject inconsistent helper targets/fields
and in-component duplicate leaves, and ignore out-of-component same-field
leaves. Missing gesture-producer signatures still do not prevent discovery.
Real-file checks also compare file discovery with a simulated loaded PE,
including zero-filled virtual section tails. Other actual versions remain
unverified; the user-reported 7.3 live result is recorded below.

### 7.3 revised instruction shape

The supplied 7.3 file originally failed eight of the eleven byte rules. Its
default compiled paths retain separate Mobile UI `0` and TouchScreen input `0`.
The revised family is selected by its instruction shape, with conflicting
families and ambiguous validated candidates rejected. No hash or version RVA
selects production behavior. The following RVAs are independent test evidence.

| 7.3 role | RVA / observed relationship |
| --- | --- |
| UI init / default selector | `0x0e907800` / `0x0e913830`; UI field `+796`, layout-result field `+824` |
| Silent / refreshing / leaf UI setters | `0x0e913990` / `0x0e907de0` / `0x0e903e00`; all use `+796` |
| Layout calculator / canvas selector | `0x0e906840` / `0x0e8fbb40`; init and refresh share the calculator, whose tail-call passes UI mode to the canvas selector |
| Input init / setter / transition | `0x0b3b3b40` / `0x0b39ead0` / `0x0b39db70`; field `+348`; init reaches the discovered setter's existing zero-mode refresh path |
| Coordinator | `0x0b39e410`; captures UI in `ebx`, input in `edi` before notification data is built; later calls both discovered setters/transitions |
| DPI / joystick width copy | `0x0ec4ee03` / `0x0f5af3fe`; retain the existing 360 DPI baseline and 1.0 width factor |
| Two settings captions | `0x0d7f74f2` / `0x07defab1`; same mobile predicate, localizer and touchscreen string slot |

The leaf precedes the calculator in 7.3. The revised component interval also
includes the calculator's validated canvas-selection target. A same-field leaf
outside that connected interval is ignored; duplicates inside it are rejected.
This still depends on the observed per-type method clustering.

In the supplied international 7.3 shape, the refreshing UI setter and input transition compare `[rcx+mode]` with
`edx` before saving arguments. Each six-byte comparison becomes a range-checked
CALL plus NOP. Its leaf helper zeroes `edx`, reproduces the original comparison,
and returns. Equality exits, comparison flags, object contents, the independent
notification argument, and all original refresh calls remain intact. The helper
does not call an engine API, adjust RSP, or use nonvolatile registers. The two
comparison helpers and joystick helper share the existing owned RX page.

The old platform-query caption window no longer identifies this file's labels.
Independent metadata decoding of initializers `0x17e9d` and `0x24ccf` identifies
literal indices `57185/57186/57187` as the keyboard/touchscreen/controller keys.
The two builders reference the touchscreen slot `0x1459c1f10` and keyboard slot
`0x1459c1f08`. Discovery requires their shared predicate, localizer, literal slot,
adjacent keyboard fallback and original fallback branches. Only these local
predicate calls become `eax=1`; global platform identity remains unchanged.

Verification covers relocated code and fields, mixed/incomplete/ambiguous
families, broken layout/input/coordinator/caption relationships, actual x64
execution of both comparisons and captions, and installation of all three
helpers in an owned suspended test child. Static IDA decoding was performed
while automatic analysis was incomplete. These sample and fixture checks do not
themselves establish menu, camera, joystick, multi-touch or streaming behavior.

User-run logs on 2026-12-15 additionally confirm that this incomplete 7.3 sample
passed actual suspended-process discovery/installation at all twelve RVAs and
that the main thread resumed. The client could not reach gameplay. The installed
marker follows helper preparation and patch readback/protection restoration;
it does not establish execution of the UI initialization or visible touch UI.
The GI launcher returns after resuming and does not log subsequent game exit
or missing-client-component failures.

On 2026-12-16 the user confirmed GI 7.3 support in live testing and authorized
the stable 0.6.2 release. This supersedes the prerelease's lack of live acceptance.
The client region, device, touch/streaming source and per-gesture results were
not specified; the confirmation applies to the user's tested setup. Final
stable archives receive offline build/package validation, without a separate
agent-run game session. The 0.6.2 release's runtime sources are unchanged from
0.6.2-pre.1. This acceptance did not establish CN 7.3 support; the later report
and source fix are recorded next.

### CN 7.3 captured-mode setter

The subsequently supplied CN 7.3 `YuanShen.exe` fails release 0.6.2 discovery:
`refreshing UI setter: expected one validated match, got 0`. Its UI initializer
selects the revised family, but its refreshing setter captures notification in
EBX and mode in R8D before the guard, rather than comparing EDX first. Current
source requires exactly one refreshing setter connected to the initializer's layout
calculator and fields. Its shared tail and decoded argument flow select the shape.
The captured shape replaces its `mov r8d,edx` with `xor r8d,r8d`, leaving the
original CMP, equality branch, notification capture and refresh chain intact.
Only the input transition needs a comparison helper in this shape.

| CN 7.3 role | Independent RVA / relationship |
| --- | --- |
| UI init / default selector | `0x0e9244d0` / `0x0e90b1d0`; mode `+840`, layout result `+764` |
| Silent / refreshing / leaf UI setters | `0x0e90eab0` / `0x0e91fe70` / `0x0e922bf0`; all use `+840` |
| Layout / canvas selector | `0x0e90f030` / `0x0e90f090`; init and refresh share layout, which reads UI mode |
| Input init / setter / transition | `0x0b3ba910` / `0x0b3b6c80` / `0x0b3b0ed0`; mode `+336` |
| Coordinator | `0x0b3b2390`; UI call at window `+0x24c`, input call at `+0x2a4` |
| DPI / joystick width copy | `0x0ec554f3` / `0x0f5bcb1e`; retain 360 DPI and width factor 1.0 |
| Two settings captions | `0x0d7f15e2` / `0x07df4f41`; shared predicate `0x0b3a36a0`, localizer `0x0b185d80`, adjacent slots `0x059cac88` / `0x059cac90` |

The coordinator now decodes instruction boundaries from its discovered entry
within a 0x400-byte evidence budget. It requires exactly one UI argument window
calling the refreshing setter and exactly one input argument window calling the
transition, in that order. Their offsets are not enumerated. The supplied builds
place the input call three bytes apart. A changed field-access encoding accounts for this shift.
The second caption's fallback starts at window `+0xdf`, versus `+0x188` in the
other supplied 7.3 build. Both captions follow their actual conditional branch
and decode the fallback operations, retries, adjacent keyboard slot and rejoin.
Their fallback offsets and instruction distances are not enumerated.

The sample hash and RVAs appear only in test/research evidence. Production
still selects instruction shapes and decoded relationships, without a region
switch, fingerprint gate or fixed-address fallback. Read-only IDA decoding was
captured while automatic analysis remained incomplete. CN caption evidence
here is instruction/data-flow agreement; the CN metadata literals were not
independently decrypted. The earlier literal-decoding evidence belongs to the
other 7.3 sample and is not reused as a CN metadata result.

Both revised shapes are covered with relocated windows and changed fields;
conflicting setter shapes, broken fields/calls, caption rejoin mismatches and
ambiguous candidates are rejected. CPU checks compare the captured setter's
clamped CMP flags and notification value with the original zero-mode path.
Owned suspended-child tests install all twelve sites with the appropriate
helpers. Real-file and simulated-loaded oracle checks pass for CN 7.3 and the
previous 7.1/7.2/7.3 samples. The public 0.6.2 archives remain the earlier,
incompatible build. The CN fix
is included in 0.6.3-pre.1. That prerelease does not repeat the earlier offline
tests, as explicitly requested by the user; package/archive identity is checked
separately from those prior execution results.

The user subsequently confirmed that CN 7.3 live testing passed on 2026-12-16
and authorized stable release 0.6.3. This updates the prerelease's pending CN
acceptance. Device, touch/streaming source and per-gesture results were not
specified, so the confirmation applies to the user's tested setup. Stable
0.6.3 retains the 0.6.3-pre.1 runtime implementation and receives offline
package checks; the agent does not separately launch its final archives in a
real game. The CN discovery failure reported in issue #5 is addressed by this
release.

### 7.2 logic review and ambiguity fix

Static analysis of the supplied 7.2 executable supports retaining all existing
eleven patches. Mobile UI and TouchScreen input remain independent states;
no new touch-enabling patch was identified. Preferred-base VAs below are
analysis evidence only; production does not consume this table.

| 7.2 evidence | Finding |
| --- | --- |
| UI initialization `0x14A211520`, default selector `0x14A211A90` | Stores UI mode at `this+880` (7.1: `+864`). The selector still chooses mobile `0`, PC `1`, and console `2`; forcing its result to zero remains appropriate. |
| Layout selection `0x14A1F6EC0`, calculator `0x14A205AB0` | Both read `+880`; modes `0/1/2` still select the mobile/PC/console canvas paths. Init and refresh both call the calculator and store its result at `+808` (7.1: `+832`). |
| UI setters `0x14A212B20`, `0x14A2193A0`, `0x14A207BF0` | Conditional, refreshing and leaf setters still write the same UI mode. Existing argument/result clamps retain their meaning. |
| Input initialization `0x14C29F420`, setter `0x14C2A8580`, transition `0x14C2A04C0` | Input field moves to `+344` (7.1: `+372`). Zero still follows the touch-only path; keyboard-with-touch, keyboard/mouse and joypad remain `1/2/3`. Existing refresh calls remain intact. |
| Coordinator `0x14C2A7620` | Still carries UI mode in `ebx`, input mode in `r14d`, contains an inlined UI store and invokes the input transition. Both arguments must still be clamped. |
| DPI `0x151D3B663`, caption `0x14D496DE3` | Same 360.0f fallback/store relationship and mobile caption branch topology. |
| Joystick copy `0x153282E89` | Still copies cached physical width into joystick `+172`; the existing factor of 1.0 and untouched gesture producers are retained. |

The original failure was reproducible before game creation:
`UI property setter: expected one validated match, got 2`.
Both `0x14A207BF0` and the unrelated `0x14FF516A0` have the identical body
`mov [rcx+880],edx; ret` and matching alignment padding. Field agreement alone
therefore no longer identifies the UI setter. The decoded shared calculator
at `0x14A205AB0` and the UI entry points bound the interval
`0x14A205AB0..0x14A2193A0`; only `0x14A207BF0` lies inside it. In 7.1 the
same relationships select `0x14BA6FD00` without version-specific branching.
The launcher continues to validate the entire discovered plan against loaded
instructions before any write.

Verification: the default nine-case CTest suite, CLI/package checks, and both
read-only GI sample oracles pass. This is static/sample and owned-fixture
evidence; it does not certify actual touchscreen delivery, camera gestures,
or live joystick behavior in 7.2.

## Joystick and gesture-path evidence

These addresses describe the analyzed 7.1 sample at preferred base
`0x140000000`; they are documentation evidence, not runtime lookup inputs.
Names come from the [recovered metadata](GI_METADATA_71.md), with instruction
and data flow checked in IDA. Obfuscated names are retained. Gesture rows record
analysis only; those producers and consumers are not patched by this path.

| Function / VA | Observed relationship |
| --- | --- |
| `MonoJoyStick_H4.Awake`, `0x152ED58E0` | Copies the cached physical screen width to the joystick's field `+172` at `0x152ED5A81`. |
| `MonoJoyStick_H4.ResetGrpJoystick`, `0x152ED45D0` | Display scale divides the configured radius by that width and multiplies by canvas width. |
| Joystick drag, `0x152ED4AA0` | Travel clamp uses `radius * renderWidth / physicalWidth`. Halving only the copied width doubles display diameter and useful travel together. |
| `BaseFinger.GetGesture`, `0x146E1CDE0` | Copies source delta `+88` into a gesture at `0x146E1CE33`, separately from position `+72` and start position `+96`. |
| `EasyTouch.CreateGesture2Finger`, `0x146FA2F10` | Writes fresh two-finger delta at `0x146FA3026` and deltaPinch at `0x146FA304C`; distance and timestamps are separate stores. |
| Camera drag, `MonoInputEasyTouch_H4` at `0x147A61010` | Reads gesture delta `+88`, then applies physical screen scale, normal/aim sensitivity and rotation scale. |
| World zoom, `MonoInputEasyTouch_H4` at `0x147A60E70` | Reads deltaPinch `+116` at `0x147A60F2D`, applies frame time and passes zoom input onward. It does not consume the DPI conversion used by camera drag. |
| `MonoLevelMapUI.InitTouchContenxt`, `0x14FEC92B0` | Initializes its `MonoExUITouch`; that component routes gestures to the current `MonoExUICamera` state. |
| `MonoExUICamera` state setup, `0x153B6A170` | Creates states including `AJMLOFMJAKH`; `GotoState` at `0x153B6CED0` installs the current state in field `+320`. |
| Map zoom state `AJMLOFMJAKH.LDEKACGBAAD` / `PLKOBFACHCM`, `0x153483700` / `0x153483800` | Instructions at `0x153483730` / `0x153483830` read the same gesture deltaPinch `+116`. They multiply by frame time and the camera's zoom ratio `+212` before invoking its zoom delegate `+456`. |

The existing 360 DPI fallback remains unchanged from 0.2.0. Changing DPI again
would couple camera drag and joystick size while leaving the observed pinch
paths unaffected. The joystick's copied width uses a factor of 1.0 to retain
the 0.2.0 size. Single-finger, two-finger and pinch producer instructions remain
byte-identical after setup, so their deltas are not scaled or rewritten.

The map pinch finding required disassembly: IDA's pseudocode for the state
callbacks omitted the floating-point data flow across the time getter and
indirect delegate. The `movss [r8+74h]` loads and following `mulss` instructions
establish this relationship; a callback's name alone does not.

## Process and code ownership

1. Open the selected EXE read-only without write/delete sharing. Discover its
   plan while holding the file across child creation.
2. Create a new, owned suspended process. Read its ASLR image base from the
   Windows x64 PEB. Snapshot executable sections and independently discover the
   loaded plan; its addresses and expected bytes must match the file plan.
3. Validate every required window before writing. Allocate one nearby 4 KiB
   helper page in that child, prepare the joystick and any mode-comparison calls, read back the helper
   code, and change its protection from RW to RX.
4. Apply and read back all patches, flush instruction caches, and restore
   original target protections. Any failure keeps the child owned and suspended
   for termination by `game::Child`. Unpublished helper allocations are freed.
5. Retain successful helper code until process exit, then resume and release
   the child. No worker, remote engine call, game-file edit, or GI DLL is used.

The joystick helper is leaf code: it leaves RSP, EFLAGS and nonvolatile
registers untouched and reproduces the original width store. Its scalar factor
is 1.0, with a range-checked rel32 call. Single-finger, two-finger and pinch
producers have no additional helpers or runtime hooks.
The revised mode-comparison helpers intentionally clamp EDX and reproduce CMP
flags; the joystick helper's register/flag contract is unchanged.

## Verification and manual acceptance

```powershell
./scripts/full.ps1 -DistDir dist/gi-pattern-touch-scale -GiSample 'C:/Samples/GI/7.1/GenshinImpact.exe'
# Discover another EXE without executing it or assuming the 7.1 oracle:
./build/windows-x64-release/Release/GITouchTests.exe --discover 'C:/Samples/GI/other/GenshinImpact.exe'
./build/windows-x64-release/Release/GITouchTests.exe --sample-7.3 'C:/Samples/GI/7.3/GenshinImpact.exe'
./build/windows-x64-release/Release/GITouchTests.exe --sample-7.3-cn 'C:/Samples/GI/7.3/CN/YuanShen.exe'
```

`-GiSample` / `--sample` retains the known 7.1 IDA oracle comparison;
`--discover` only checks signature/relationship acceptance, not compatibility.
Neither executes the supplied EXE. `GITouch` requires no game files and covers:

- File and simulated loaded discovery, relocated code and changed fields;
  missing/ambiguous signatures, field disagreement, branch changes, invalid
  targets, overlap, conflicts, write/readback failures, and unprepared hooks.
- Real x64 execution of UI/input substitutions, the DPI/caption branches, and
  the joystick helper through its installed rel32 call. Gesture producer
  windows must be untouched by the plan; independent harnesses execute their
  original stores with positive/negative/zero deltas and check unchanged values,
  source data, surrounding fields, timestamps and registers.
- Protection restoration, RX helpers, freed helper allocations and owned
  suspended-child cleanup. Only the test executable is launched by these tests.

Live acceptance must record client name, client/host resolution and game build.
Compare with 0.2.0 using the same scene and settings: joystick diameter and
edge travel; fixed-distance camera drag and aim; map pinch in/out; world zoom;
stationary fingers; taps, menus and simultaneous movement/camera interaction.
Check several frame rates and resolution/aspect-ratio combinations. This path
does not calibrate camera or zoom speed, or change upstream streaming input
transformations.

### Cross-version relationship discovery

Both compiler families use the shared notification/layout instruction tail to
find the refreshing UI setter. The tail must call the initializer's layout
calculator and write its result field. Discovery searches backward by at most
0x180 bytes for a supported stack frame, then decodes the argument flow forward.
It checks the initialization guard, UI comparison/store fields and registers,
notification capture, canvas call and common tail. Supported NOP padding may
move these operations. The saved-mode patch or six-byte comparison helper is
selected from the actual argument flow, with its offset decoded dynamically.
Two fully connected candidates are rejected, including different supported
argument flows. A copied tail with unrelated operands does not become a match.
The former long refreshing-setter signatures and separate CN signature have
been replaced with short stack-frame anchors and this common validator.

The revised input initializer decodes a 0x160-byte prefix to locate its unique
stack-restoring setter tail and the unique zero-mode block that jumps to it.
It follows the inspected platform comparisons for EAX=0 and requires that path
to reach the discovered zero block. Block and tail offsets are decoded, while
the known platform decision semantics and argument ABI remain required.

The coordinator finds its two connected argument/call windows within a
0x400-byte decoded prefix. Duplicate connected windows, changed arguments,
wrong targets and reversed call order are rejected.

Both revised captions decode their actual fallback branch and the following
semantic sequence. The initialization check precedes a fallback predicate,
then two conditional retries return to the touchscreen literal. The terminal
keyboard literal must be the adjacent preceding slot and rejoin the same load.
Both contexts must agree on predicate, localizer, touchscreen slot and fallback
predicate. NOPs and different branch encodings may change the internal
distances. Fallback entry and sequence budgets are 0x1000 and 0x300 bytes.
The original platform-query caption in the older family retains its own rules.

The UI property setter still requires the validated UI component interval and
decoded field. Padding after RET is decoded separately, supporting single-byte
NOP/INT3 and supported multi-byte NOPs beginning with 66 or 0F. Discovery retains
at least eight fixed bytes for its dynamically field-bound candidate search.
It captures the complete padding instruction so the existing eight-byte patch
never extends beyond the validated window. This does not establish type
ownership for a leaf moved outside the component interval.

All budgets bound work and evidence and may reject a future build with larger
or differently encoded code. Linear decoding of the coordinator/input prefix
remains limited to the observed compiler shape. Unknown register assignments,
unsupported instructions, stack frames and ambiguous evidence are rejected.
No exception-directory, version/hash gate or fixed-RVA fallback is introduced.
File and loaded discovery independently run the same validation.

Regression on 2026-12-16 rebuilt GITouchTests and TouchUILaunch. The GITouch case
covers refresh padding and dynamic patch offsets in all three argument shapes,
moved coordinator calls and zero-mode blocks, duplicated connected calls,
incorrect platform branches, moved/padded caption fallback blocks, retry/slot/
rejoin failures and different leaf padding. Transformed fixtures also compare
file and simulated-loaded plans, including patch offsets, replacements and
helper kinds. Existing CPU/helper and owned suspended-child installation checks
remain in the same test case. All four supplied sample oracles pass
(11/11/12/12). The full suite passes 20/20 CTest cases, the generated-schema
check, 320 CLI checks and the memory-discovery boundary check. The local
package is under `dist/gi-matching-20261216`. External ZZZ/SR sample checks
and the optional NTE SDK host were skipped. No new real-game or streaming
acceptance was performed.
