"""Stage an experimental read-only vendor layer for the 6.12 graphics trial."""
import argparse
from pathlib import Path
import re
from shutil import copy2
from subprocess import PIPE, check_output, run


def needed(path):
    return check_output(['patchelf', '--print-needed', path], text=True).splitlines()


def vendor_extract(image, path):
    return check_output(['debugfs', '-R', f'cat {path}', image], text=True,
                        stderr=PIPE)


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(data)


def stage_image(build, source, stock, linker, out, composer_only, mesa=None, ndk=None):
    stage = out / 'vendor'
    stage.mkdir(parents=True)
    labels = {}

    def copy(src, rel, label='same_process_hal_file'):
        dst = stage / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        copy2(src, dst)
        labels[rel] = label
        return dst

    composer_name = 'android.hardware.composer.hwc3-service.drm'
    allocator_name = 'android.hardware.graphics.allocator@4.0-service.minigbm'
    mapper_name = 'android.hardware.graphics.mapper@4.0-impl.minigbm.so'
    mapper_stock_name = 'android.hardware.graphics.mapper@4.0-impl-mediatek.so'
    roots = {'lib64': [], 'lib': []}
    driver_dependencies = {arch: {} for arch in roots}
    if mesa:
        if ndk is None:
            raise ValueError("Mesa staging requires the matching NDK")
        sysroot = ndk / 'toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib'
        for arch, mesa_build, triple in zip(roots, mesa, ('aarch64-linux-android', 'arm-linux-androideabi')):
            for name, subdir in (('EGL', 'egl'), ('GLESv1_CM', 'mesa/glapi/es1api'),
                                 ('GLESv2', 'mesa/glapi/es2api')):
                lib = copy(mesa_build / 'src' / subdir / f'lib{name}.so',
                           f'{arch}/egl/lib{name}_mesa.so')
                run(['patchelf', '--set-soname', lib.name, lib], check=True)
                roots[arch].append(lib)
            driver_dependencies[arch] = {
                'libgallium_dri.so': mesa_build / 'src/gallium/targets/dri/libgallium_dri.so',
                'libc++_shared.so': sysroot / triple / 'libc++_shared.so',
            }
    for name, domain in ((composer_name, 'composer'), (allocator_name, 'allocator')):
        rel = f'bin/hw/{name}'
        roots['lib64'].append(copy(build / 'vendor' / rel, rel, f'hal_graphics_{domain}_default_exec'))
    for arch_dir in roots:
        rel = f'{arch_dir}/hw/{mapper_stock_name}'
        src = build / f'vendor/{arch_dir}/hw/{mapper_name}'
        roots[arch_dir].append(copy(src, rel))
        if not composer_only and not mesa:
            rel = f'{arch_dir}/hw/vulkan.pastel.so'
            src = next((build / partition / rel for partition in ('vendor', 'system')
                        if (build / partition / rel).is_file()), None)
            if src is None:
                raise FileNotFoundError(f'SwiftShader is required at {rel}')
            roots[arch_dir].append(copy(src, rel))

    modern_versions = set('libc++.so libcutils.so libbase.so libui.so libdrm.so '
                          'libgralloctypes.so libdmabufheap.so'.split())
    sections = {}
    section = None
    for line in linker.read_text().splitlines():
        if line.startswith('['):
            section = line
            sections.setdefault(section, {})
        elif section and '.shared_libs = ' in line:
            prop, names = line.split(' = ', 1)
            sections[section][prop] = set(names.split(':'))
    vendor_exports = {lib for prop, libs in sections['[vendor]'].items()
                      if prop.startswith('namespace.default.link.') for lib in libs}
    sphal_exports = {lib for prop, libs in sections['[system]'].items()
                     if prop.startswith('namespace.sphal.link.') for lib in libs}
    shared = (vendor_exports & sphal_exports) - modern_versions

    links = []
    for arch_dir, initial in roots.items():
        queue = list(initial)
        private = {}
        while queue:
            obj = queue.pop(0)
            for name in needed(obj):
                if name in shared:
                    continue
                if name not in private:
                    src = driver_dependencies[arch_dir].get(name)
                    if src is None:
                        src = next((build / partition / arch_dir / name for partition in ('vendor', 'system')
                                    if (build / partition / arch_dir / name).is_file()), None)
                    if src is None or not src.is_file():
                        raise ValueError(f'{obj.name} requires {name}, absent from the build outputs')
                    rel = f'{arch_dir}/t402aa_graphics_{name}'
                    dst = copy(src, rel)
                    run(['patchelf', '--set-soname', dst.name, dst], check=True)
                    private[name] = dst
                    queue.append(dst)
                    links.append(f'{arch_dir}\t{name}\t{src}\t{dst.name}')
                run(['patchelf', '--replace-needed', name, private[name].name, obj], check=True)

    aosp_composer = source / 'external/drm_hwcomposer/hwc3'
    aosp_gralloc = source / 'external/minigbm/cros_gralloc/gralloc4'
    composer_rc = (aosp_composer / 'hwc3-drm.rc').read_text()
    allocator_rc = (aosp_gralloc / f'{allocator_name}.rc').read_text()
    settings = {
        'etc/init/android.hardware.graphics.composer@2.1-service.rc': composer_rc,
        'etc/init/android.hardware.graphics.allocator@4.0-service-mediatek.rc': allocator_rc,
        'etc/vintf/manifest/hwc3-drm.xml': (aosp_composer / 'hwc3-drm.xml').read_text(),
        't402aa-init.rc': Path(__file__).with_name('t402aa-graphics-init.rc').read_text(),
    }
    for path, value in settings.items():
        write(stage / path, value)
    props = vendor_extract(stock, '/build.prop')
    if props.count('\nro.hardware.egl=meow\n') != 1:
        raise ValueError('Expected exactly one stock EGL property')
    if mesa:
        props = props.replace('\nro.hardware.egl=meow\n', '\nro.hardware.egl=mesa\n')
    elif not composer_only:
        props = props.replace('\nro.hardware.egl=meow\n', '\nro.hardware.egl=angle\n')
        props += '\nro.hardware.vulkan=pastel\n'
    props += '\nvendor.hwc.backend_override=client\n'
    write(stage / 'build.prop', props)
    # The overlaid HAL directories keep the stock labels used by passthrough discovery.
    contexts = ['/vendor(/.*)? u:object_r:vendor_file:s0',
                '/vendor/lib(64)?/hw u:object_r:vendor_hal_file:s0',
                '/vendor/etc(/.*)? u:object_r:vendor_configs_file:s0',
                r'/vendor/t402aa-init\.rc u:object_r:vendor_configs_file:s0']
    contexts.extend(f'/vendor/{re.escape(path)} u:object_r:{kind}:s0'
                    for path, kind in sorted(labels.items()))
    write(out / 'file_contexts', '\n'.join(contexts) + '\n')
    write(out / 'library-sources.tsv', '\n'.join(links) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'source', 'stock', 'linker', 'out'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--composer-only', action='store_true',
                        help='keep the installed EGL and Vulkan selection')
    parser.add_argument('--mesa', nargs=2, type=Path, metavar=('ARM64_BUILD', 'ARM_BUILD'),
                        help='select Mesa EGL and stage the two Android builds')
    parser.add_argument('--ndk', type=Path, help='NDK used to build the Mesa libraries')
    args = parser.parse_args()
    if args.mesa and (args.composer_only or args.ndk is None):
        parser.error('--mesa requires --ndk and conflicts with --composer-only')
    stage_image(args.build, args.source, args.stock, args.linker, args.out,
                args.composer_only, args.mesa, args.ndk)


if __name__ == '__main__':
    main()
