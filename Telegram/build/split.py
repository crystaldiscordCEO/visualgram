import concurrent.futures
import json
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import time

CONFIG = os.environ.get('SPLIT_CONFIG', 'Release')
IMPL = 'CMakeFiles/impl-' + CONFIG + '.ninja'
SPLIT_IMPL = 'CMakeFiles/split-impl.ninja'
STATE = 'split'
COMPILE = re.compile(r'^(?:C|CXX)_COMPILER__')
DIRTY = re.compile(r'^\[\d+/\d+\] Building (?:C|CXX) object (.+?)\s*$')
BROKEN_PCH = re.compile(r'error C(?:1852|1853|1902|2855|2859|3859)\b')
PCH = 'cmake_pch'
AUTOGEN = re.compile(r'_autogen/timestamp(?:_' + CONFIG + r')?$')
FIRST_BUILD = 1577836800
CHUNK = 1 << 20


def fail(text):
    print('::error::' + text)
    sys.exit(1)


def pack(target, fill):
    with open(target, 'wb') as output:
        with subprocess.Popen(
                ['zstd', '-q', '-3', '-T0', '-c'],
                stdin=subprocess.PIPE,
                stdout=output) as process:
            with tarfile.open(
                    fileobj=process.stdin,
                    mode='w|',
                    bufsize=CHUNK) as archive:
                fill(archive)
    if process.returncode:
        fail('Could not pack ' + str(target))


def unpack(source, out):
    with subprocess.Popen(
            ['zstd', '-q', '-d', '-c', str(source)],
            stdout=subprocess.PIPE) as process:
        with tarfile.open(
                fileobj=process.stdout,
                mode='r|',
                bufsize=CHUNK) as archive:
            archive.extractall(out, filter='tar')
        while process.stdout.read(CHUNK):
            pass
    if process.returncode:
        fail('Could not unpack ' + str(source))


def split_names(text):
    return [name for name in re.split(r'(?<!\$) +', text) if name]


def plain(name):
    return re.sub(r'\$(.)', r'\1', name).replace('\\', '/')


def read_edges(out):
    result = []
    with open(out / IMPL, encoding='utf-8') as file:
        for line in file:
            if not line.startswith('build '):
                continue
            outputs, rest = re.split(r'(?<!\$): ', line[6:].strip(), maxsplit=1)
            rule, _, inputs = rest.partition(' ')
            result.append({
                'outputs': [name for name in split_names(outputs) if name != '|'],
                'rule': rule,
                'inputs': [
                    name for name in split_names(inputs)
                    if name not in ('|', '||')],
            })
    return result


def find_root(edges):
    for edge in edges:
        if edge['rule'].startswith('CXX_EXECUTABLE_LINKER__Telegram_'):
            return edge['outputs'][0]
    fail('Telegram executable is not found in the ninja manifest.')


def find_needed(edges, root):
    producers = {}
    for edge in edges:
        for name in edge['outputs']:
            producers[plain(name)] = edge
    seen = set()
    queue = [plain(root)]
    while queue:
        name = queue.pop()
        if name in seen:
            continue
        seen.add(name)
        if name in producers:
            queue.extend(plain(value) for value in producers[name]['inputs'])
    return seen


def write_split_manifest(out):
    with open(out / IMPL, encoding='utf-8') as source:
        with open(out / SPLIT_IMPL, 'w', encoding='utf-8', newline='\n') as target:
            for line in source:
                if line.startswith('build '):
                    rule = re.split(r'(?<!\$): ', line, maxsplit=1)[1]
                    if COMPILE.match(rule) or rule.startswith('CUSTOM_COMMAND'):
                        line = line.split(' || ', 1)[0].rstrip() + '\n'
                target.write(line)


def run_ninja(out, manifest, *arguments):
    command = ['ninja', '-f', manifest, *arguments]
    broken = False
    with subprocess.Popen(
            command,
            cwd=out,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding='utf-8',
            errors='replace') as process:
        for line in process.stdout:
            print(line, end='', flush=True)
            broken = broken or bool(BROKEN_PCH.search(line))
    return process.returncode, broken


def build(out, names, *arguments):
    if not names:
        return 0, False
    manifest = 'split.ninja'
    with open(out / manifest, 'w', encoding='utf-8', newline='\n') as file:
        file.write('include ' + SPLIT_IMPL + '\n')
        file.write('build split_targets: phony $\n    ')
        file.write(' $\n    '.join(names) + '\n')
    return run_ninja(out, manifest, *arguments, 'split_targets')


def find_pch(edges):
    return [
        name for edge in edges for name in edge['outputs']
        if COMPILE.match(edge['rule']) and PCH in name]


def remove_pch(out, edges):
    for name in find_pch(edges):
        (out / plain(name)).unlink(missing_ok=True)


def build_objects(out, edges, names, *arguments):
    code, broken = build(out, names, *arguments)
    if code and broken:
        print('Precompiled headers from another machine do not fit, rebuilding them.')
        remove_pch(out, edges)
        code, broken = build(out, names, *arguments)
    return code


def find_dirty(out, edges, root):
    with open(out / 'full.ninja', 'w', encoding='utf-8', newline='\n') as file:
        file.write('include ' + IMPL + '\n')
    result = subprocess.run(
        ['ninja', '-f', 'full.ninja', '-n', root.replace('$', '')],
        cwd=out,
        capture_output=True,
        text=True,
        encoding='utf-8',
        errors='replace')
    if result.returncode:
        print(result.stdout[-4000:] + result.stderr[-4000:])
        fail('Could not plan the build.')
    raw = {
        plain(name): name
        for edge in edges if COMPILE.match(edge['rule'])
        for name in edge['outputs']}
    names = [
        plain(match.group(1))
        for match in map(DIRTY.match, result.stdout.splitlines()) if match]
    return [raw[name] for name in names if name in raw]


def weigh(name, sizes):
    path = plain(name)
    if re.search(r'\.c\.(?:obj|o)$', path):
        return 1
    base = 10 if '/Telegram.dir/' in path else 6
    return base + sizes.get(path, 0) / 20000


def make_shards(edges, names, count):
    sizes = {}
    for edge in edges:
        if COMPILE.match(edge['rule']) and edge['inputs']:
            source = plain(edge['inputs'][0])
            if os.path.isfile(source):
                sizes[plain(edge['outputs'][0])] = os.path.getsize(source)
    shards = [[] for _ in range(count)]
    loads = [0] * count
    for name in sorted(names, key=lambda value: -weigh(value, sizes)):
        index = loads.index(min(loads))
        shards[index].append(name)
        loads[index] += weigh(name, sizes)
    return shards


def prepare(out, count, limit):
    edges = read_edges(out)
    root = find_root(edges)
    needed = find_needed(edges, root)
    write_split_manifest(out)
    generated, scanned, headers = [], [], []
    for edge in edges:
        names = [plain(name) for name in edge['outputs']]
        if not needed.intersection(names):
            continue
        if edge['rule'] == 'CUSTOM_COMMAND':
            late = any(AUTOGEN.search(name) for name in names)
            (scanned if late else generated).append(edge['outputs'][0])
        elif COMPILE.match(edge['rule']) and any(PCH in name for name in names):
            headers.append(edge['outputs'][0])
    print('Generated:', len(generated), 'scanned:', len(scanned), 'headers:', len(headers))
    for names in (generated, scanned + headers):
        if build_objects(out, edges, names):
            fail('Preparation failed.')
    dirty = find_dirty(out, edges, root)
    print('Objects to build:', len(dirty))
    if len(dirty) <= limit:
        if build_objects(out, edges, dirty, '-k', '0'):
            fail('Compilation failed.')
        shards = []
    else:
        shards = make_shards(edges, dirty, count)
    (out / STATE).mkdir(exist_ok=True)
    (out / STATE / 'shards.json').write_text(json.dumps(shards))
    output = os.environ.get('GITHUB_OUTPUT')
    if output:
        with open(output, 'a') as file:
            file.write('shards=' + json.dumps(list(range(len(shards)))) + '\n')


def compile_shard(out, index, target):
    edges = read_edges(out)
    names = json.loads((out / STATE / 'shards.json').read_text())[index]
    code = build_objects(out, edges, names, '-k', '0')
    files = [plain(name) for name in names if (out / plain(name)).is_file()]
    print('Built', len(files), 'of', len(names))
    times = {name: os.stat(out / name).st_mtime_ns for name in files}
    (out / STATE / 'times.json').write_text(json.dumps(times))
    part = STATE + '/part-' + str(index) + '/'

    def fill(archive):
        archive.add(out / '.ninja_log', part + 'ninja_log')
        archive.add(out / '.ninja_deps', part + 'ninja_deps')
        archive.add(out / STATE / 'times.json', part + 'times.json')
        for name in files:
            archive.add(out / name, name)

    pack(target, fill)
    if code:
        fail('Compilation failed.')


def read_log(path):
    lines = path.read_text(encoding='utf-8').splitlines()
    entries = {}
    for line in lines[1:]:
        fields = line.split('\t')
        if len(fields) == 5:
            entries[fields[3]] = line
    return lines[0], entries


def read_deps(path):
    data = path.read_bytes()
    header = data[:16]
    names = []
    records = {}
    offset = 16
    while offset + 4 <= len(data):
        size = struct.unpack_from('<I', data, offset)[0]
        offset += 4
        is_record = bool(size & 0x80000000)
        size &= 0x7FFFFFFF
        if offset + size > len(data):
            break
        if is_record:
            values = struct.unpack_from('<%dI' % (size // 4), data, offset)
            records[names[values[0]]] = (
                data[offset + 4:offset + 12],
                [names[value] for value in values[3:]])
        else:
            names.append(data[offset:offset + size - 4].rstrip(b'\0'))
        offset += size
    return header, records


def write_deps(path, header, records):
    ids = {}
    chunks = [header]

    def identify(name):
        if name not in ids:
            ids[name] = len(ids)
            padded = name + b'\0' * (-len(name) % 4)
            chunks.append(struct.pack('<I', len(padded) + 4))
            chunks.append(padded)
            chunks.append(struct.pack('<I', ~ids[name] & 0xFFFFFFFF))
        return ids[name]

    for name, (stamp, inputs) in records.items():
        target = identify(name)
        values = [identify(value) for value in inputs]
        chunks.append(struct.pack('<I', (12 + 4 * len(values)) | 0x80000000))
        chunks.append(struct.pack('<I', target) + stamp)
        chunks.append(struct.pack('<%dI' % len(values), *values))
    path.write_bytes(b''.join(chunks))


def merge(out, archives):
    log_header, log = read_log(out / '.ninja_log')
    deps_header, deps = read_deps(out / '.ninja_deps')
    edges = read_edges(out)
    for edge in edges:
        if COMPILE.match(edge['rule']):
            (out / plain(edge['outputs'][0])).parent.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda path: unpack(path, out), archives))
    for part in sorted((out / STATE).glob('part-*')):
        times = json.loads((part / 'times.json').read_text())
        header, part_log = read_log(part / 'ninja_log')
        part_header, part_deps = read_deps(part / 'ninja_deps')
        if header != log_header or part_header != deps_header:
            fail('Ninja versions differ between jobs.')
        for name, stamp in times.items():
            os.utime(out / name, ns=(stamp, stamp))
            if name in part_log:
                log[name] = part_log[name]
            if name.encode() in part_deps:
                deps[name.encode()] = part_deps[name.encode()]
        shutil.rmtree(part)
        print(part.name, len(times))
    (out / '.ninja_log').write_text(
        log_header + '\n' + '\n'.join(log.values()) + '\n',
        encoding='utf-8',
        newline='\n')
    write_deps(out / '.ninja_deps', deps_header, deps)
    print('Objects left:', len(find_dirty(out, edges, find_root(edges))))


def save(out, target):
    times = {}
    for folder, _, names in os.walk(out):
        for name in names:
            path = pathlib.Path(folder) / name
            relative = path.relative_to(out).as_posix()
            if relative != STATE + '/out_times.json':
                times[relative] = os.stat(path).st_mtime_ns
    (out / STATE).mkdir(exist_ok=True)
    (out / STATE / 'out_times.json').write_text(json.dumps(times))
    pack(target, lambda archive: archive.add(out, '.'))


def load(out, source):
    out.mkdir(parents=True, exist_ok=True)
    unpack(source, out)
    times = json.loads((out / STATE / 'out_times.json').read_text())
    for name, stamp in times.items():
        os.utime(out / name, ns=(stamp, stamp))


def read_sources(root, prefix=''):
    listing = subprocess.run(
        ['git', 'ls-files', '--stage', '-z'],
        cwd=root,
        check=True,
        capture_output=True).stdout.decode('utf-8')
    for record in listing.split('\0'):
        if not record:
            continue
        info, name = record.split('\t', 1)
        mode, blob, _ = info.split()
        if mode == '160000':
            if (root / name / '.git').exists():
                yield from read_sources(root / name, prefix + name + '/')
        else:
            yield prefix + name, blob


def sync(root, out):
    path = out / STATE / 'sources.json'
    known = json.loads(path.read_text()) if path.exists() else {}
    now = int(time.time()) if known else FIRST_BUILD
    result = {}
    changed = 0
    for name, blob in read_sources(root):
        file = root / name
        if file.is_symlink() or not file.is_file():
            continue
        old = known.get(name)
        stamp = old[1] if old and old[0] == blob else now
        changed += stamp == now
        os.utime(file, (stamp, stamp))
        result[name] = [blob, stamp]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(result))
    print('Sources:', len(result), 'changed:', changed)


def main():
    command, *arguments = sys.argv[1:]
    paths = [pathlib.Path(value).resolve() for value in arguments]
    if command == 'sync':
        sync(paths[0], paths[1])
    elif command == 'prepare':
        prepare(paths[0], int(arguments[1]), int(arguments[2]))
    elif command == 'compile':
        compile_shard(paths[0], int(arguments[1]), paths[2])
    elif command == 'merge':
        merge(paths[0], paths[1:])
    elif command == 'save':
        save(paths[0], paths[1])
    elif command == 'load':
        load(paths[0], paths[1])
    else:
        fail('Unknown command: ' + command)


main()
