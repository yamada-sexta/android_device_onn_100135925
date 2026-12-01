"""Prepare an Android Mesa cross file and library metadata for one ABI."""
import argparse
from pathlib import Path
import textwrap
from subprocess import check_output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('aosp', type=Path)
    parser.add_argument('ndk', type=Path)
    parser.add_argument('out', type=Path)
    parser.add_argument('arch', choices=('aarch64', 'arm'))
    args = parser.parse_args()
    aosp = args.aosp.resolve()
    ndk = args.ndk.resolve()
    out = args.out.resolve()
    arch = args.arch
    libdir = 'lib64' if arch == 'aarch64' else 'lib'
    product = aosp / 'out-onn-a17/target/product/100135925'
    libs = out / 'android-libs'
    pc = out / 'pkgconfig'
    libs.mkdir(parents=True, exist_ok=True)
    pc.mkdir(exist_ok=True)

    headers = {
        'cutils': ('system/core/libcutils/include',),
        'hardware': ('hardware/libhardware/include_all', 'system/core/libsystem/include',
                     'frameworks/native/libs/arect/include', 'system/core/libcutils/include'),
        'log': ('system/logging/liblog/include',),
        'sync': ('system/core/libsync/include',),
        'nativewindow': ('frameworks/native/libs/nativewindow/include', 'frameworks/native/libs/nativebase/include',
                         'frameworks/native/libs/arect/include',
                         'system/core/libsystem/include', 'system/core/libcutils/include'),
        'libdrm': ('external/libdrm', 'external/libdrm/include/drm'),
        'expat': ('external/expat/lib',),
        'zlib': (),
    }
    for name, directories in headers.items():
        library = {'libdrm': 'drm', 'zlib': 'z'}.get(name, name)
        version = {'libdrm': '2.4.124', 'expat': '2.7.1', 'zlib': '1.3.2'}.get(name, '1.0')
        include_dirs = [aosp / directory for directory in directories]
        for directory in include_dirs:
            if not directory.is_dir():
                raise FileNotFoundError(directory)
        if name != 'zlib':
            filename = f'lib{library}.so'
            matches = (product / partition / libdir / filename for partition in ('vendor', 'system', 'system_ext'))
            source = next(path for path in matches if path.is_file())
            link = libs / filename
            if link.is_symlink():
                if link.resolve() != source.resolve():
                    raise ValueError(f'{link} refers to the wrong Android product library')
            else:
                link.symlink_to(source)
        flags = ' '.join(f'-I{directory}' for directory in include_dirs)
        (pc / f'{name}.pc').write_text(
            f'Name: {name}\nDescription: Android product {name}\nVersion: {version}\n'
            f'Libs: -L{libs} -l{library}\nCflags: {flags}\n')

    bin_dir = ndk / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
    target = 'aarch64-linux-android31' if arch == 'aarch64' else 'armv7a-linux-androideabi31'
    for name in (f'{target}-clang', f'{target}-clang++', 'llvm-ar', 'llvm-strip'):
        if not (bin_dir / name).exists():
            raise FileNotFoundError(bin_dir / name)
    cross_file = f'''\
    [binaries]
    c = '{bin_dir}/{target}-clang'
    cpp = '{bin_dir}/{target}-clang++'
    ar = '{bin_dir}/llvm-ar'
    strip = '{bin_dir}/llvm-strip'
    pkg-config = '{check_output(['which', 'pkg-config'], text=True).strip()}'

    [host_machine]
    system = 'android'
    cpu_family = '{arch}'
    cpu = '{'armv8-a' if arch == 'aarch64' else 'armv7-a'}'
    endian = 'little'

    [properties]
    needs_exe_wrapper = true
    pkg_config_libdir = '{pc}'
    '''
    (out / 'android.cross').write_text(textwrap.dedent(cross_file))


if __name__ == '__main__':
    main()
