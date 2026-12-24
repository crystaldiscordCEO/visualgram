import os
import pathlib
import subprocess
import sys
import time

out = pathlib.Path(sys.argv[1]).resolve()
exe = out / 'Release' / 'VisualGram.exe'
report = []


def run(title, command, **variables):
    started = time.time()
    result = subprocess.run(command, cwd=out, env={**os.environ, **variables}, capture_output=True, text=True, errors='replace', shell=isinstance(command, str))
    spent = time.time() - started
    line = f'{title}: {spent:.0f} s, code {result.returncode}'
    print(line, flush=True)
    if result.returncode:
        print(result.stdout[-3000:], result.stderr[-1000:], flush=True)
    report.append(line)
    return result


def link(title, **variables):
    exe.unlink(missing_ok=True)
    result = run(title, ['ninja', '-f', 'build-Release.ninja', 'Release/VisualGram.exe'], **variables)
    if exe.exists():
        report.append(f'    exe {exe.stat().st_size / 1e6:.0f} MB')
    return result


def total():
    size = sum(path.stat().st_size for path in out.rglob('*.obj'))
    libraries = sum(path.stat().st_size for path in out.rglob('*.lib'))
    report.append(f'objects {size / 1e9:.1f} GB, libraries {libraries / 1e9:.1f} GB')


total()
result = link('link, first', _LINK_='/time+')
print('\n'.join(line for line in result.stdout.splitlines() if 'time' in line.lower() or 'Pass' in line or 'Interval' in line)[:3000])
link('link, second')
link('link without ICF', _LINK_='/OPT:NOICF')

names = [
    'history/history_item', 'history/history_widget', 'boxes/star_gift_box', 'window/window_session_controller',
    'data/data_session', 'api/api_updates', 'intro/intro_start', 'boxes/about_box',
    'settings/sections/settings_main', 'info/profile/info_profile_actions', 'calls/calls_call', 'media/view/media_view_overlay_widget',
]
for name in names:
    target = f'Telegram/CMakeFiles/Telegram.dir/Release/SourceFiles/{name}.cpp.obj'
    path = out / target
    if not path.exists():
        report.append('missing ' + name)
        continue
    command = subprocess.run(['ninja', '-f', 'build-Release.ninja', '-t', 'commands', target], cwd=out, capture_output=True, text=True).stdout.strip().splitlines()[-1]
    before = path.stat().st_size
    run(name + ' plain', command)
    plain = path.stat().st_size
    run(name + ' inline', command, CL='/Zc:inline')
    report.append(f'    {name}: {before / 1e6:.1f} MB, {plain / 1e6:.1f} MB, with /Zc:inline {path.stat().st_size / 1e6:.1f} MB')

run('compact', ['compact', '/c', '/i', '/q', '/s:' + str(out), '*.obj', '*.lib'])
link('link, compressed objects')
print('\n==== REPORT')
print('\n'.join(report))
