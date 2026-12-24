import re
import struct

LINE = re.compile(r'^([\w.]+)#([0-9a-f]+)\s*(.*?)\s*=\s*(.+?);')
PLAIN = {'int': '<i', 'double': '<d'}


def present(fields, name):
    value = fields.get(name)
    return value is not None and value is not False


class Schema:
    def __init__(self, path):
        self.by_name = {}
        self.by_id = {}
        for line in open(path, encoding='utf-8'):
            match = LINE.match(line.strip())
            if not match or match[1] == 'vector':
                continue
            args = []
            for part in match[3].split():
                if part.startswith('{'):
                    continue
                name, kind = part.split(':', 1)
                flag = re.match(r'(\w+)\.(\d+)\?(.+)', kind)
                args.append((name, flag[3], flag[1], int(flag[2])) if flag else (name, kind, None, 0))
            entry = (match[1], int(match[2], 16), args, match[4])
            self.by_name[match[1]] = entry
            self.by_id[entry[1]] = entry

    def write(self, value, kind):
        if kind == 'true':
            return b''
        if kind in PLAIN:
            return struct.pack(PLAIN[kind], value)
        if kind == 'long':
            return struct.pack('<Q', value & 0xFFFFFFFFFFFFFFFF)
        if kind in ('string', 'bytes'):
            data = value.encode() if isinstance(value, str) else value
            head = bytes([len(data)]) if len(data) < 254 else b'\xfe' + struct.pack('<I', len(data))[:3]
            data = head + data
            return data + bytes(-len(data) % 4)
        if kind == 'Bool':
            return struct.pack('<I', 0x997275b5 if value else 0xbc799737)
        if kind.startswith('Vector<'):
            inner = kind[7:-1]
            return struct.pack('<Ii', 0x1cb5c415, len(value)) + b''.join(self.write(item, inner) for item in value)
        name, fields = value if isinstance(value, tuple) else (value, {})
        _, id, args, _ = self.by_name[name]
        unknown = set(fields) - {arg[0] for arg in args}
        if unknown:
            raise ValueError(f'{name}: unknown {unknown}')
        out = struct.pack('<I', id)
        for arg, kind, flags, bit in args:
            if kind == '#':
                bits = 0
                for other, _, holder, index in args:
                    if holder == arg and present(fields, other):
                        bits |= 1 << index
                out += struct.pack('<I', bits)
            elif flags is None or present(fields, arg):
                if arg not in fields:
                    raise ValueError(f'{name}: no {arg}')
                out += self.write(fields[arg], kind)
        return out

    def read(self, data, position=0, kind='!X'):
        if kind == 'true':
            return True, position
        if kind in PLAIN:
            size = struct.calcsize(PLAIN[kind])
            return struct.unpack_from(PLAIN[kind], data, position)[0], position + size
        if kind == 'long':
            return struct.unpack_from('<q', data, position)[0], position + 8
        if kind in ('string', 'bytes'):
            size, start = data[position], position + 1
            if size == 254:
                size, start = int.from_bytes(data[position + 1:position + 4], 'little'), position + 4
            value = data[start:start + size]
            end = start + size
            end += (position - end) % 4
            return (value.decode(errors='replace') if kind == 'string' else value), end
        id = struct.unpack_from('<I', data, position)[0]
        position += 4
        if kind == 'Bool':
            return id == 0x997275b5, position
        if kind.startswith('Vector<'):
            count = struct.unpack_from('<i', data, position)[0]
            position += 4
            result = []
            for _ in range(count):
                item, position = self.read(data, position, kind[7:-1])
                result.append(item)
            return result, position
        name, _, args, _ = self.by_id[id]
        fields = {}
        for arg, inner, flags, bit in args:
            if inner == '#':
                fields[arg] = struct.unpack_from('<I', data, position)[0]
                position += 4
            elif flags is None or fields[flags] & (1 << bit):
                fields[arg], position = self.read(data, position, inner)
        return (name, fields), position
