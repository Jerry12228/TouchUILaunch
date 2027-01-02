"""Exercise CLI output and argument rejection without UAC or game operations."""
import argparse
import subprocess
import shutil
import uuid
import time
import ctypes
from contextlib import contextmanager
from pathlib import Path


@contextmanager
def fixture_directory(parent):
    # mkdir's inherited ACL works with restricted Windows tokens, unlike
    # Python 3.13 TemporaryDirectory's private mode-0700 DACL.
    fixture = parent / ('cli fixture 中文 ' + uuid.uuid4().hex)
    fixture.mkdir()
    try:
        yield fixture
    finally:
        assert fixture.resolve().parent == parent.resolve() and not fixture.is_symlink()
        shutil.rmtree(fixture)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('launcher', type=Path)
    parser.add_argument('--probe-game', type=Path)
    args = parser.parse_args()
    launcher = args.launcher.resolve()
    checks = 0

    def run(options, code, logged=False, help_output=False):
        nonlocal checks
        result = subprocess.run([str(launcher), *options], capture_output=True, timeout=120)
        assert result.returncode == code, (options, result.returncode, result.stderr)
        if logged or help_output:
            assert result.stdout or result.stderr, (options, 'expected output')
        else:
            assert not result.stdout and not result.stderr, (options, 'expected silence')
        checks += 1
        return result

    for help_flag in ('--help', '-h'):
        result = run([help_flag], 0, help_output=True)
        assert b'TouchUILaunch' in result.stdout
        assert b'--log' in result.stdout
        assert b'--extra' in result.stdout
        assert b'--nte-launcher' in result.stdout
        assert b'--nte-direct' in result.stdout
        assert b'--nte-official' in result.stdout
        assert b'--nte-no-inject' in result.stdout
        assert b'--nte-region' in result.stdout
        assert b'--ef-launcher' in result.stdout
        assert b'--in-launcher' in result.stdout
        assert b'-skiplauncher' in result.stdout
        assert all(flag in result.stdout for flag in (b'--GI', b'--SR', b'--ZZZ', b'--WW', b'--NTE', b'--EF', b'--AK', b'--PP', b'--AP', b'--IN', b'--WWM'))
        assert b'-CloudGame -CloudGamePlatform=Android' in result.stdout
        assert b'ntunisdk.cfg' in result.stdout
        assert b'-start=azurpromilia_launcher -clientPlatform=android' in result.stdout
        for removed in (b'--status', b'--disable', b'--enable', b'--pid', b'--zzz-button-layout', b'--ap-pc-touch', b'--ap-atlas-only'):
            assert removed not in result.stdout

    for options in (['--zzz-button-layout'], ['--ZZZ', '--zzz-button-layout'], ['--GI', '--zzz-button-layout'],
                    ['--SR', '--zzz-button-layout'], ['--WW', '--zzz-button-layout'],
                    ['--ZZZ', '--zzz-button-layout', '--zzz-button-layout'],
                    ['--status'], ['--disable'], ['--enable'], ['--pid', '12345'],
                    ['--unknown'], ['--game'], ['--ZZZ', '--probe', '--probe'], [],
                    ['--extra'], ['--ZZZ', '--extra'], ['--ZZZ', '--extra', 'one', '--extra', 'two'],
                    ['--GI'], ['--SR'], ['--GI', '--SR'], ['--ZZZ', '--GI'],
                    ['--GI', '--GI'], ['--SR', '--SR'], ['--ZZZ', '--ZZZ'],
                    ['--GI', '--probe'], ['--SR', '--probe-auto'],
                    ['--WW'], ['--WW', '--WW'], ['--WW', '--GI'],
                    ['--SR', '--WW'], ['--ZZZ', '--WW'],
                    ['--WW', '--probe'], ['--WW', '--probe-auto'],
                    ['--NTE'], ['--NTE', '--NTE'], ['--NTE', '--ZZZ'],
                    ['--NTE', '--GI'], ['--NTE', '--WW'], ['--NTE', '--SR'],
                    ['--NTE', '--probe'], ['--NTE', '--probe-auto'],
                    ['--EF'], ['--EF', '--EF'], ['--EF', '--ZZZ'], ['--EF', '--NTE'],
                    ['--EF', '--GI'], ['--EF', '--SR'], ['--EF', '--WW'],
                    ['--EF', '--probe'], ['--EF', '--probe-auto'],
                    ['--AK'], ['--AK', '--AK'], ['--AK', '--ZZZ'], ['--AK', '--EF'],
                    ['--AK', '--GI'], ['--AK', '--SR'], ['--AK', '--WW'], ['--AK', '--NTE'],
                    ['--AK', '--probe'], ['--AK', '--probe-auto'],
                    ['--PP'], ['--PP', '--PP'], ['--PP', '--ZZZ'], ['--PP', '--NTE'],
                    ['--PP', '--GI'], ['--PP', '--SR'], ['--PP', '--WW'], ['--PP', '--EF'], ['--PP', '--AK'],
                    ['--PP', '--probe'], ['--PP', '--probe-auto'],
                    ['--AP'], ['--AP', '--AP'], ['--AP', '--ZZZ'], ['--AP', '--WW'],
                    ['--AP', '--GI'], ['--AP', '--SR'], ['--AP', '--NTE'], ['--AP', '--EF'],
                    ['--AP', '--AK'], ['--AP', '--PP'],
                    ['--AP', '--probe'], ['--AP', '--probe-auto'],
                    ['--IN'], ['--IN', '--IN'], ['--IN', '--ZZZ'], ['--IN', '--NTE'],
                    ['--IN', '--GI'], ['--IN', '--SR'], ['--IN', '--WW'], ['--IN', '--EF'],
                    ['--IN', '--AK'], ['--IN', '--PP'], ['--IN', '--AP'],
                    ['--IN', '--probe'], ['--IN', '--probe-auto'],
                    ['--WWM'], ['--WWM', '--WWM'], ['--WWM', '--ZZZ'], ['--WWM', '--NTE'],
                    ['--WWM', '--GI'], ['--WWM', '--SR'], ['--WWM', '--WW'], ['--WWM', '--EF'],
                    ['--WWM', '--AK'], ['--WWM', '--PP'], ['--WWM', '--AP'], ['--WWM', '--IN'],
                    ['--WWM', '--probe'], ['--WWM', '--probe-auto'],
                    ['--in-launcher'], ['--IN', '--in-launcher'],
                    ['--ef-launcher'], ['--EF', '--ef-launcher'],
                    ['--ZZZ', '--game', 'a', '--game', 'b']):
        run(options, 2)
        result = run(['--log', *options], 2, logged=True)
        assert b'ERROR:' in result.stderr
        # Diagnostics work even if an invalid option occurs before --log.
        if options not in (['--game'], ['--extra'], ['--ZZZ', '--extra'], ['--ef-launcher'], ['--EF', '--ef-launcher'], ['--in-launcher'], ['--IN', '--in-launcher']):
            run([*options, '--log'], 2, logged=True)

    missing_game = str(launcher.parent / 'missing-cli-fixture' / 'ZenlessZoneZero.exe')
    run(['--ZZZ', '--probe', '--game', missing_game], 2)
    run(['--ZZZ', '--probe', '--game', missing_game, '--log'], 2, logged=True)
    # Values of --extra are never reinterpreted as launcher options.
    run(['--ZZZ', '--extra', '--log', '--probe', '--game', missing_game], 2)
    for selection, name in (('--GI', 'YuanShen.exe'), ('--SR', 'StarRail.exe'), ('--ZZZ', 'ZenlessZoneZero.exe'),
                            ('--WW', 'Client-Win64-Shipping.exe'), ('--NTE', 'HTGame.exe'), ('--EF', 'Endfield.exe'), ('--AK', 'Arknights.exe'), ('--PP', 'PetitPlanet.exe'), ('--AP', 'AzurPromilia.exe'), ('--IN', 'X6Game-Win64-Shipping.exe'), ('--WWM', 'wwm.exe'), ('--WWM', 'yysls.exe')):
        missing = str(launcher.parent / 'missing-cli-fixture' / name)
        run([selection, '--game', missing, '--log'], 2, logged=True)
        result = run([selection, '--game', missing, '--extra', '-screen-width 1920', '--log'], 2, logged=True)
        assert b'Game executable not found' in result.stderr

    # Suspended copies of our tiny fixture, never game binaries. An internal
    # relaunch marker prevents UAC even if the already-running check regresses.
    child_fixture = launcher.parent / 'MobileUITestChild.exe'
    assert child_fixture.is_file(), child_fixture
    with fixture_directory(launcher.parent) as fixture:
        for selection, name in (('--GI', 'YuanShen.exe'), ('--GI', 'GenshinImpact.exe'),
                                ('--SR', 'StarRail.exe'), ('--ZZZ', 'ZenlessZoneZero.exe'),
                                ('--WW', 'Client-Win64-Shipping.exe'), ('--NTE', 'HTGame.exe'), ('--EF', 'Endfield.exe'), ('--AK', 'Arknights.exe'), ('--PP', 'PetitPlanet.exe'), ('--AP', 'AzurPromilia.exe'), ('--IN', 'X6Game-Win64-Shipping.exe'), ('--WWM', 'wwm.exe'), ('--WWM', 'yysls.exe')):
            exe = fixture / name
            shutil.copyfile(child_fixture, exe)
            for probe in ('--probe', '--probe-auto'):
                if selection != '--ZZZ':
                    result = run([selection, '--game', str(exe), probe, '--log'], 2, logged=True)
                    assert b'support --ZZZ only' in result.stderr
            wrong = '--SR' if selection != '--SR' else '--GI'
            result = run(['--game', str(exe), wrong, '--log'], 2, logged=True)
            assert b'does not match' in result.stderr
            with subprocess.Popen([str(exe)], creationflags=0x4 | subprocess.CREATE_NO_WINDOW) as child:
                try:
                    options = ['--game', str(exe), selection, '--elevation-relaunch']
                    run(options, 2)
                    result = run([*options, '--log'], 2, logged=True)
                    assert b'already running' in result.stderr
                    assert child.poll() is None, 'launcher must not terminate an existing process'
                    # A different installation path still cannot bypass the family check.
                    alternate = fixture / 'another installation'
                    alternate.mkdir(exist_ok=True)
                    shutil.copyfile(child_fixture, alternate / name)
                    result = run([selection, '--game', str(alternate / name), '--log', '--elevation-relaunch'], 2, logged=True)
                    assert b'already running' in result.stderr
                finally:
                    child.kill()
                    child.wait(timeout=10)
        # Copy the launcher alone: WW must not need the touch DLL, game modules,
        # or suspended initialization. The relaunch marker prevents real UAC;
        # a standard token must fail its elevation guard before starting WW.
        # NTE relay option validation happens before elevation or process creation.
        for options in (
                ['--ZZZ', '--game', str(fixture / 'ZenlessZoneZero.exe'), '--in-launcher', 'a'],
                ['--IN', '--game', str(fixture / 'X6Game-Win64-Shipping.exe'), '--in-launcher', 'a', '--in-launcher', 'b'],
                ['--IN', '--game', str(fixture / 'X6Game-Win64-Shipping.exe'), '--in-launcher', str(fixture / 'not-launcher.exe')]):
            run(['--log', *options], 2, logged=True)
        in_wrong_arch = fixture / 'launcher.exe'
        in_wrong_arch.write_bytes(b'not a PE executable')
        result = run(['--IN', '--game', str(fixture / 'X6Game-Win64-Shipping.exe'), '--in-launcher', str(in_wrong_arch), '--log'], 2, logged=True)
        assert b'Invalid IN launcher PE header' in result.stderr
        for options in (
                ['--ZZZ', '--game', str(fixture / 'ZenlessZoneZero.exe'), '--ef-launcher', 'a'],
                ['--EF', '--game', str(fixture / 'Endfield.exe'), '--ef-launcher', 'a', '--ef-launcher', 'b'],
                ['--EF', '--game', str(fixture / 'Endfield.exe'), '--ef-launcher', str(fixture / 'not-Games.exe')]):
            run(['--log', *options], 2, logged=True)
        unsigned_parent = fixture / 'Games.exe'
        shutil.copyfile(child_fixture, unsigned_parent)
        result = run(['--EF', '--game', str(fixture / 'Endfield.exe'), '--ef-launcher', str(unsigned_parent), '--log'], 2, logged=True)
        assert b'signature is not trusted' in result.stderr
        for options in (
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-direct', '--nte-direct'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-direct', '--nte-launcher', 'a'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-official', '--nte-official'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-no-inject', '--nte-no-inject'],
                ['--ZZZ', '--game', str(fixture / 'ZenlessZoneZero.exe'), '--nte-no-inject'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-direct', '--nte-official'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-official', '--nte-region', 'Global'],
                ['--ZZZ', '--game', str(fixture / 'ZenlessZoneZero.exe'), '--nte-official'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-direct', '--nte-region', 'invalid'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-direct', '--nte-region', 'CN', '--nte-region', 'Global'],
                ['--ZZZ', '--game', str(fixture / 'ZenlessZoneZero.exe'), '--nte-direct'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-launcher'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-launcher', 'a', '--nte-launcher', 'b'],
                ['--ZZZ', '--game', str(fixture / 'ZenlessZoneZero.exe'), '--nte-launcher', 'a'],
                ['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-launcher', str(fixture / 'missing-launcher.exe')]):
            run(['--log', *options], 2, logged=True)
        wrong_arch = fixture / 'NTEGlobalLauncher.exe'
        wrong_arch.write_bytes(b'not a PE executable')
        result = run(['--NTE', '--game', str(fixture / 'HTGame.exe'), '--nte-launcher', str(wrong_arch), '--log'], 2, logged=True)
        assert b'Invalid NTE launcher PE header' in result.stderr
        for mode in ([], ['--nte-direct'], ['--nte-region', 'CN'], ['--nte-region', 'Global']):
            result = run(['--NTE', *mode, '--game', str(fixture / 'HTGame.exe'), '--elevation-relaunch', '--log'], 2, logged=True)
            assert b'NTE direct login requires the installed Client directory layout' in result.stderr
        result = run(['--NTE', '--nte-official', '--game', str(fixture / 'HTGame.exe'), '--elevation-relaunch', '--log'], 2, logged=True)
        assert b'Invalid NTE launcher PE header' in result.stderr, 'official mode must select the launcher route'
        result = run(['--NTE', '--nte-official', '--nte-launcher', str(wrong_arch), '--game', str(fixture / 'HTGame.exe'), '--elevation-relaunch', '--log'], 2, logged=True)
        assert b'Invalid NTE launcher PE header' in result.stderr
        sdk_folder = fixture / 'NTEGlobal'
        sdk_folder.mkdir()
        (sdk_folder / 'WPGameClientSDK_64.dll').write_bytes(b'not a PE executable')
        result = run(['--NTE', '--nte-direct', '--game', str(fixture / 'HTGame.exe'), '--elevation-relaunch', '--log'], 2, logged=True)
        assert b'NTE direct login requires the installed Client directory layout' in result.stderr
        standalone = fixture / launcher.name
        shutil.copyfile(launcher, standalone)
        ap = ['--AP', '--game', str(fixture / 'AzurPromilia.exe'), '--elevation-relaunch', '--log']
        result = run([*ap, '--ap-atlas-only', '--log'], 2, logged=True)
        assert b'Unknown or incomplete argument' in result.stderr
        result = run([*ap, '--ap-pc-touch', '--log'], 2, logged=True)
        assert b'Unknown or incomplete argument' in result.stderr
        # A suspended fixture proves AP reaches the running check.
        payload = fixture / 'TouchUILaunch.dll'
        shutil.copyfile(launcher.parent / 'TouchUILaunch.dll', payload)
        with subprocess.Popen([ap[2]], creationflags=0x4 | subprocess.CREATE_NO_WINDOW) as child:
            try:
                result = subprocess.run([str(standalone), *ap], capture_output=True, timeout=15)
                assert result.returncode == 2 and b'already running' in result.stderr, result.stderr
                assert child.poll() is None
                checks += 1
            finally:
                child.kill()
                child.wait(timeout=10)
        payload.unlink()
        # Default --NTE requires TouchUILaunch.dll before UAC/creation;
        # optional --nte-no-inject skips the DLL requirement and proceeds to layout checks.
        result = subprocess.run([str(standalone), '--NTE', '--game', str(fixture / 'HTGame.exe'), '--elevation-relaunch', '--log'],
                                capture_output=True, timeout=15)
        assert result.returncode == 2 and b'Selected payload DLL missing' in result.stderr, (result.returncode, result.stderr)
        checks += 1
        result = subprocess.run([str(standalone), '--NTE', '--nte-no-inject', '--game', str(fixture / 'HTGame.exe'), '--elevation-relaunch', '--log'],
                                capture_output=True, timeout=15)
        assert result.returncode == 2 and b'NTE direct login requires the installed Client directory layout' in result.stderr, (result.returncode, result.stderr)
        checks += 1
        result = subprocess.run([str(standalone), '--PP', '--game', str(fixture / 'PetitPlanet.exe'), '--elevation-relaunch', '--log'],
                                capture_output=True, timeout=15)
        assert result.returncode == 2 and b'Selected payload DLL missing' in result.stderr, (result.returncode, result.stderr)
        checks += 1
        result = subprocess.run([str(standalone), '--EF', '--game', str(fixture / 'Endfield.exe'), '--elevation-relaunch', '--log'],
                                capture_output=True, timeout=15)
        assert result.returncode == 2 and b'Selected payload DLL missing' in result.stderr, (result.returncode, result.stderr)
        checks += 1
        result = subprocess.run([str(standalone), '--AP', '--game', str(fixture / 'AzurPromilia.exe'), '--elevation-relaunch', '--log'],
                                capture_output=True, timeout=15)
        assert result.returncode == 2 and b'Selected payload DLL missing' in result.stderr, (result.returncode, result.stderr)
        checks += 1
        result = subprocess.run([str(standalone), '--IN', '--game', str(fixture / 'X6Game-Win64-Shipping.exe'), '--elevation-relaunch', '--log'],
                                capture_output=True, timeout=15)
        assert result.returncode == 2 and b'Selected payload DLL missing' in result.stderr, (result.returncode, result.stderr)
        checks += 1
        ww = fixture / 'Client-Win64-Shipping.exe'
        # WWM must reject missing NtUniSdkBase.dll before UAC/launch and must not require TouchUILaunch.dll.
        wwm_exe = fixture / 'wwm.exe'
        result = subprocess.run([str(standalone), '--WWM', '--game', str(wwm_exe), '--elevation-relaunch', '--log'],
                                capture_output=True, timeout=15)
        assert result.returncode == 2 and b'NtUniSdkBase.dll' in result.stderr, (result.returncode, result.stderr)
        checks += 1
        (fixture / 'NtUniSdkBase.dll').write_bytes(b'stub')
        (fixture / 'ntunisdk_config').write_text('{"EB":"1"}', encoding='utf-8')
        result = subprocess.run([str(standalone), '--WWM', '--game', str(wwm_exe), '--elevation-relaunch'],
                                capture_output=True, timeout=15)
        assert not result.stdout and not result.stderr, 'WWM defaults to silence'
        if ctypes.windll.shell32.IsUserAnAdmin():
            assert result.returncode == 0, (result.returncode, result.stderr)
            assert not (fixture / 'ntunisdk.cfg').exists(), 'WWM must remove temporary ntunisdk.cfg after game exit'
        else:
            assert result.returncode == 2, 'WWM must require administrator privileges'
            result = subprocess.run([str(standalone), '--WWM', '--game', str(wwm_exe), '--elevation-relaunch', '--log'],
                                    capture_output=True, timeout=15)
            assert result.returncode == 2 and b'Elevation did not grant administrator privileges' in result.stderr
            assert not (fixture / 'ntunisdk.cfg').exists(), 'WWM must not stage ntunisdk.cfg after failed elevation'
            checks += 1
        (fixture / 'NtUniSdkBase.dll').unlink()
        (fixture / 'ntunisdk_config').unlink()
        checks += 1
        extra = '--fixture-extra "two words" "中文 路径" "embedded \\"quote\\"" "trailing\\\\"'
        result = subprocess.run([str(standalone), '--WW', '--game', str(ww), '--extra', extra, '--elevation-relaunch'],
                                capture_output=True, timeout=15)
        assert not result.stdout and not result.stderr, 'WW defaults to silence'
        report = fixture / 'ww-launch-passed.txt'
        if ctypes.windll.shell32.IsUserAnAdmin():
            assert result.returncode == 0, (result.returncode, result.stderr)
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                if report.is_file() and report.read_text().startswith('PASS:'):
                    break
                time.sleep(0.05)
            else:
                raise AssertionError('WW child did not receive cloud arguments followed by exact extra arguments/cwd or survive launcher exit')
        else:
            assert result.returncode == 2, 'WW must require administrator privileges'
            result = subprocess.run([str(standalone), '--WW', '--game', str(ww), '--extra', extra, '--elevation-relaunch', '--log'],
                                    capture_output=True, timeout=15)
            assert result.returncode == 2 and b'Elevation did not grant administrator privileges' in result.stderr
            assert not report.exists(), 'WW must not start after failed elevation'
            checks += 1
        checks += 1
    if args.probe_game:
        for probe in ('--probe', '--probe-auto'):
            options = [probe, '--game', str(args.probe_game.resolve()), '--ZZZ']
            run(options, 0)
            result = run([*options, '--log'], 0, logged=True)
            assert b'Probe passed.' in result.stdout
            assert b'"button_layout"' in result.stdout and b'"available"' in result.stdout
    print(f'PASS: {checks} CLI checks for {launcher}')


if __name__ == '__main__':
    main()
