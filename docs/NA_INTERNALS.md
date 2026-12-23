# Nexus Anima experimental UI selection

`--NA --game <NexusAnima.exe> --log` requests the candidate mobile UI layout.
This is a sample-bound experiment on `codex/na-touch-ui`. Visible mobile HUD,
movement, camera control, multitouch and streaming have not received live
acceptance. Ready means only that the original UI setter returned normally
and its platform key read back as `1` on the game window thread.

For the 0.7 experimental release, the developer has no closed-beta eligibility
and therefore cannot conduct live-game tests. Offline fixtures and static
sample matching do not establish that the UI or gameplay input works. The
sample is user-labeled 0.75.0 CN; its installed runtime version was not
independently verified.

## Scope and evidence

The supplied GameAssembly sample has SHA-256
`bae7dfeebd61970338db158773d69f1c68041fca8ad945faaaffac28383df5cc`.
Its client version is unknown. The profile requires PE timestamp `0x6abd8d73`,
SizeOfImage `0x091f1000`, and all three exact 64-byte entry anchors in read-only
executable sections and live executable pages. A mismatch rejects setup before
creating hooks. This identifies a narrow supported code layout, not a complete
module integrity proof or cross-version resolver.

The production profile is intentionally local to `games/na`. It is independent
of the ZZZ resolver and reads only the loaded module. No metadata file, name
decoder, external dump or containing research workspace is a runtime or build
dependency. [na_profile.hpp](../games/na/include/na_profile.hpp) records the RVAs
relative to the loaded image, not preferred-base absolute addresses.

| Native role | Sample RVA | Observed behavior |
| --- | --- | --- |
| UI manager getter | `0x041fc1c0` | Returns the current UI manager after type checks |
| UI platform recomputation | `0x0424faf0` | Selects key `1/2` from configuration; inlines the setter |
| UI platform setter | `0x04253a90` | Writes instance `+564` (`0x234`), reselects Canvas configuration and notifies registered adapters |

The separate input manager chooses modes `1/2/3` and reads Touchscreen events.
It is not detoured in this experiment. An enum with members `None/Mobile/PC`
and the UI selection data flow support testing UI key `1`, but the literal
mapping has not been independently recovered. The experimental key is not
presented as a verified runtime enum value. Mobile HUD assets may be absent,
and game hotfix dispatch may change the behavior of the native switch path.

The three validated native entries do not consume an incoming MethodInfo
argument in this sample. The exact native ABI is getter `() -> pointer`,
recompute `(self) -> void`, setter `(self, Int32) -> void`. This contract must
be rechecked before adapting another build.

## Call flow, threading and lifetime

The launcher accepts only a new, owned `NexusAnima.exe`. It rejects existing
processes before and after the launch mutex, requires the adjacent shared
DLL, creates exclusive NA Log/Ready/Failed events, preloads the DLL with the
child suspended and then resumes main. A startup failure/120-second timeout
cleans up only this invocation's owned child. There is no attach/PID option.

The shared dispatcher requires all three NA events, including a quiet Log
event, and rejects conflicts with every other game activation. The worker
checks the process filename, pins the payload and GameAssembly, identifies
the process's visible Unity window and validates the module profile.

[na_hooks.hpp](../games/na/include/na_hooks.hpp) installs three MinHook detours:

- The getter forwards first, preserves the returned manager, and repairs a
  missing candidate UI selection through the original setter. This covers
  initialization that completed before hooks were installed and later drift.
- The recompute hook replaces only eligible window-thread platform selection
  with the original setter using key `1`, covering the inlined assignment.
- The setter hook preserves the instance and substitutes key `1` for eligible
  game requests. It calls the original once and verifies readback afterwards.

Eligibility requires the window owner thread, an initialized adapter-list
field (`+152`), current platform state in `0..2`, an active experiment and no
reentry. Null/early initialization and other threads forward normally. The
worker performs no managed calls and does not attach an arbitrary thread;
setter requests originate only inside the game's intercepted native calls on
its window thread. No managed object is retained between callbacks.

The original setter owns Canvas reselection and adapter notifications. The
experiment does not directly write manager fields, synthesize touch events,
change SDK platform identity or override the separate input control mode.
Stable getter calls avoid repeated setter requests. Reentry forwards, so
notifications that query the manager cannot recurse into another repair.

Readback failure, unexpected object state or an exception in injected repair
deactivates substitution and signals Failed. An exception from a setter
invoked by the game keeps its normal propagation after fault recording. A
failed original call never increments completion. Installed callbacks remain
resident and forward after deactivation; this is not a public unload/reload
facility. If enabling hooks might have partially succeeded, their owner and
trampolines are retained. Failures before enabling roll back only hooks
created by this session and preserve an existing MinHook owner. Test-only
removal requires quiescent callers.

The worker publishes Ready after a completed original setter call and readback,
then exits. Hooks continue to enforce the candidate key until process exit.
There is no pause shortcut in this first NA implementation; relaunch normally
without the tool for comparison. Logs are opt-in at `logs/na-<pid>.log` beside
the EXE/DLL, and distinguish the candidate key/readback from visible UI success.

## Verification and live acceptance

Default CTest `NexusAnima` runs `NexusAnimaTests` without game files. Owned
fixtures exercise rebased profile validation and rejection, all three real
detours, reentry, thread isolation, initialization delay, idempotence, fresh
manager instances, drift repair, failed readback, C++ and native exceptions,
foreign hook conflicts and readiness priority. Fixture field offsets differ
from the sample. Profile bytes in inert mapped pages are never executed.

The shared `PayloadDispatch` suite loads the actual DLL in owned fixture
processes and checks NA exclusivity, partial/conflicting events, wrong process
identity and no false Ready. CLI verification covers NA validation, help,
duplicate/mixed selectors, explicit paths and preservation of existing owned
fixture processes.

An optional explicitly supplied external sample is checked read-only:

```powershell
./build/na-touch-ui/Release/NexusAnimaTests.exe --sample C:/Samples/NA/GameAssembly.dll
```

It compares PE identity and all three anchors without loading/executing the
sample. This does not establish successful live injection or UI switching.

On 2026-12-23 the Release build/package completed, all 22 default CTest cases
passed, the CLI suite passed 394 checks, and the memory-boundary check passed.
NA's owned test executable passed 69 checks, and the supplied sample passed
14 read-only checks. The first full run exposed a missing NA include root in
the boundary-check tool; that root was added and the remaining check rerun
successfully. Optional ZZZ/SR/GI samples and the NTE SDK host were not tested.
No real game was launched; the supplied NA directory contained the module
and IDA files rather than a runnable client executable.

For manual acceptance, exit the game, run `--NA --game <installed
NexusAnima.exe> --log`, and retain both launcher and `na-<pid>.log` logs. Record
whether startup reaches Ready, whether the login/settings/world HUD changes,
whether a movement joystick and combat controls exist, and whether mouse,
single touch and simultaneous joystick/camera touch work. Compare a normal
launch after exiting. If key `1` reads back but the layout is unchanged, treat
that as evidence about this candidate path; do not add input-mode forcing or
declare resources absent solely from the Ready message.
