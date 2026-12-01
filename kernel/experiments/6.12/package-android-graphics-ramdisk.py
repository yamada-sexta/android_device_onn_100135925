"""Replace the first-stage entry point and add the read-only graphics filesystem."""
from argparse import ArgumentParser
from gzip import compress, decompress
from pathlib import Path
from stat import S_IFREG, S_ISLNK


HEADER_SIZE = 110
MAGIC = b'070701'
TRAILER = b'TRAILER!!!'


def align(offset):
    return (offset + 3) & ~3


def archive_records(archive):
    cursor = 0
    while True:
        header = archive[cursor:cursor + HEADER_SIZE]
        if len(header) != HEADER_SIZE or not header.startswith(MAGIC):
            raise ValueError(f'Invalid newc magic at {cursor}')
        fields = [int(header[i:i + 8], 16) for i in range(6, HEADER_SIZE, 8)]
        name_end = cursor + HEADER_SIZE + fields[11]
        name = archive[cursor + HEADER_SIZE:name_end - 1]
        data_start = align(name_end)
        data_end = data_start + fields[6]
        next_entry = align(data_end)
        yield name, fields, archive[cursor:next_entry], archive[data_start:data_end]
        if name == TRAILER:
            if any(archive[next_entry:]):
                raise ValueError('The reference has more entries after its newc trailer')
            return
        cursor = next_entry


def record(name, mode, inode, payload):
    fields = (inode, mode, 0, 0, 1, 0, len(payload), 0, 0, 0, 0, len(name) + 1, 0)
    head = MAGIC + b''.join(f'{value:08x}'.encode() for value in fields) + name + b'\0'
    return head.ljust(align(len(head)), b'\0') + payload.ljust(align(len(payload)), b'\0')


def package(reference, init, graphics, normal_boot_only, output, debug_platform_policy=None):
    original = list(archive_records(decompress(reference.read_bytes())))
    candidates = [(name, fields, payload) for name, fields, _, payload in original if name == b'init']
    if len(candidates) != 1 or not S_ISLNK(candidates[0][1][1]) or candidates[0][2] != b'/system/bin/init':
        raise ValueError('The reference init entry does not match the combined ramdisk')
    image_name = b't402aa-vendor-graphics.erofs'
    next_inode = 1 + max(fields[0] for _, fields, _, _ in original)
    additions = {image_name: graphics.read_bytes()}
    if debug_platform_policy is not None:
        additions[b'force_debuggable'] = b''
        additions[b'userdebug_plat_sepolicy.cil'] = debug_platform_policy.read_bytes()
    if any(name in additions for name, _, _, _ in original):
        raise ValueError('The reference already contains a staged graphics or debug policy file')
    remapped = []
    early_system_dirs = {b'system/bin', b'system/etc', b'system/etc/ramdisk'}
    for name, fields, entry, _ in original:
        if name == b'init':
            remapped.append(record(name, S_IFREG | 0o750, fields[0], init.read_bytes()))
        elif name == TRAILER:
            remapped.extend(record(extra, S_IFREG | 0o400, inode, data)
                            for inode, (extra, data) in enumerate(additions.items(), next_inode))
            remapped.append(entry)
        elif normal_boot_only and name == b'system/bin/recovery':
            remapped.append(record(name, S_IFREG | 0o444, fields[0], b''))
        elif (not normal_boot_only or not name.startswith(b'system/')
              or name in early_system_dirs or name.startswith(b'system/etc/ramdisk/')):
            remapped.append(entry)
    updated = b''.join(remapped)
    verified = {name: payload for name, _, _, payload in archive_records(updated)}
    assert verified[b'init'] == init.read_bytes()
    assert all(verified[name] == data for name, data in additions.items())
    output.write_bytes(compress(updated, compresslevel=9, mtime=0))


def main():
    parser = ArgumentParser(description=__doc__)
    for name in ('reference', 'init', 'graphics', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--normal-boot-only', action='store_true',
                        help='remove recovery userspace from the initial ramdisk')
    parser.add_argument('--debug-platform-policy', type=Path,
                        help='use a supplied platform CIL on the unlocked test device')
    args = parser.parse_args()
    package(args.reference, args.init, args.graphics, args.normal_boot_only, args.output,
            args.debug_platform_policy)


if __name__ == '__main__':
    main()
