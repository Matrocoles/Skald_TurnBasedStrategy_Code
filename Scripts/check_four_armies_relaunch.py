"""Run on a new Four Armies natural tactical-artifact report after closing the peers."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

CHECKS = {
    'BattleSave': ('Warband restored', 'Fate restored', 'Legend records matched', 'Postbattle custody saved'),
    'BattleRestore': ('Warband restored', 'Fate restored', 'Legend records matched', 'Postbattle custody restored'),
    'AtlasRestart': ('Quitting restored Fate', 'Atlas restart returned to lobby with cleared session',
                     'Atlas same-process fresh manual deployment verified'),
}


def verify(mode, log):
    for message in CHECKS[mode]:
        if '[ArtifactStandalone] ' + message not in log:
            raise RuntimeError(f'{mode} missing {message}')
    return [int(x) for x in re.findall(r'Legend records matched Count=(\d+)', log)]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('report', help='Fresh NetworkMatch-... directory name')
    parser.add_argument('--engine-root', type=Path, default=Path('D:/UE5.5.4'))
    parser.add_argument('--resolution', choices=['1600x900','2560x1080'], default='1600x900')
    parser.add_argument('--art-of-war', action='store_true', help='Restore an Art of War postbattle fixture in the same combat mode.')
    parser.add_argument('--champions', action='store_true', help='Restore a Champions fixture with the same pilot flags.')
    parser.add_argument('--withdrawal-save', action='store_true', help='Restore the isolated post-withdrawal snapshot.')
    parser.add_argument('--archive-probe', action='store_true', help='Include a controlled fallen Legend in the disposable copy only.')
    args = parser.parse_args()
    if args.champions and not args.art_of_war:
        parser.error('--champions requires --art-of-war')
    root = Path(__file__).resolve().parents[1]
    if not re.fullmatch(r'NetworkMatch-[A-Za-z0-9_-]+', args.report):
        parser.error('Expected a NetworkMatch directory basename')
    diagnostics = root / 'Saved/Diagnostics'
    raw = (diagnostics / args.report / 'Host.log').read_text(encoding='utf-8', errors='replace')
    marker = 'Withdrawal fixture saved' if args.withdrawal_save else 'Postbattle fixture saved'
    if '[ArtifactStandalone] ' + marker not in raw or '-SkaldFourArmies' not in raw:
        parser.error('Expected a Four Armies postbattle fixture')
    if ('[ArtOfWar] Measured combat enabled' in raw) != args.art_of_war:
        parser.error('The fixture and relaunch must use the same Art of War mode')
    if ('[Champions] Battle feats enabled' in raw) != args.champions:
        parser.error('The fixture and relaunch must use the same Champions mode')
    slot = 'Automation_Artifact_' + args.report
    if args.withdrawal_save:
        slot += '_Withdrawal'
    if (root / 'Saved/SaveGames' / (slot + '_Live.sav')).exists():
        parser.error('Live slot exists. Use a fresh test report to preserve it.')
    out = Path(tempfile.mkdtemp(prefix='FourArmies-', dir=diagnostics))
    print(out, flush=True)
    w, h = args.resolution.split('x')
    editor = args.engine_root / 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
    for mode in CHECKS:
        log = out / (mode + '.log')
        cmd = [str(editor), str(root/'Skald.uproject'), '/Game/Blueprints/Maps/Skald_Lobby',
               '-game', '-unattended', '-nosound', '-nop4', '-nosplash', '-dx12', '-RenderOffscreen',
               '-windowed', '-ForceRes', '-ResX='+w, '-ResY='+h, '-SkaldFourArmies', '-SkaldFourArmiesOptimized',
               '-ExecCmds=ShowFlag.AmbientCubemap 0', '-SkaldArtifactStandalone='+mode,
               '-SkaldArtifactFixtureSlot='+slot, f'-SkaldCouncilCapture={out / mode}', f'-abslog={log}']
        if mode == 'AtlasRestart':
            cmd.extend(['-SkaldFateRestart', '-SkaldAtlasRun'])
        elif args.archive_probe:
            cmd.append('-SkaldArchiveProbe')
        if args.art_of_war:
            cmd.append('-SkaldArtOfWar')
        if args.champions:
            cmd.append('-SkaldChampions')
        subprocess.run(cmd, cwd=root, check=True, timeout=360)
        text = log.read_text(encoding='utf-8', errors='replace')
        counts = verify(mode, text)
        if args.archive_probe and mode != 'AtlasRestart':
            if not any(counts) or f'Archive probe validated Cold={int(mode == "BattleRestore")}' not in text:
                raise RuntimeError(f'{mode} did not restore the requested archived Legend')
        print(mode, 'passed', flush=True)
        if mode == 'BattleRestore' and not any(counts):
            print('No populated Legend records in fixture. Legend persistence remains open.')


if __name__ == '__main__':
    main()
