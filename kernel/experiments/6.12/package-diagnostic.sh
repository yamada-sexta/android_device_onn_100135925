#!/usr/bin/env bash
# Build and verify an Android boot v2 kernel diagnostic without accessing USB.
set -euo pipefail

if (( $# < 5 || $# > 7 )); then
    echo "Usage: $0 KERNEL DTB LK_REFERENCE OUT CLANG_BIN [EXTRA_CMDLINE [MODULE]]" >&2
    exit 2
fi

source_dir=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(git -C "$source_dir" rev-parse --show-toplevel)
kernel=$(realpath "$1")
dtb=$(realpath "$2")
reference=$(realpath "$3")
out=$(realpath -m "$4")
clang_bin=$(realpath "$5")
extra_cmdline=${6:-}
module=${7:-}
module_name=sspm_v1
module_flags=()
if [[ ${T402AA_DIAGNOSTIC_DRM:-0} == 1 ]]; then
    test -n "$module"
    module_name=simpledrm
    module_flags=(-DT402AA_DIAGNOSTIC_DRM)
fi
aosp="$root/workspace/lineageos/.repo/onn-android17"
tools="$aosp/system/tools/mkbootimg"
avb="$aosp/out-onn-a17/host/linux-x86/bin/avbtool"
key="$aosp/external/avb/test/data/testkey_rsa2048.pem"
kernel_out="$root/workspace/kernel/t402aa-612/out-t402aa-radios"

cd "$root"
mkdir -p "$out"
test ! -e "$out/boot.img"
"$clang_bin/clang" --version > "$out/compiler.txt"
"$clang_bin/clang" --target=aarch64-linux-gnu -isystem "$kernel_out/usr/include" \
    -Wall -Wextra -Werror -Os -ffreestanding -fno-builtin -fno-stack-protector \
    "${module_flags[@]}" -nostdlib -static -fuse-ld=lld "$source_dir/diagnostic-init.c" -o "$out/init"
"$clang_bin/llvm-readelf" -h -l "$out/init" > "$out/init.elf.txt"

cat > "$out/ramdisk.files" <<LIST
dir /dev 0755 0 0
nod /dev/console 0600 0 0 c 5 1
nod /dev/kmsg 0600 0 0 c 1 11
nod /dev/null 0666 0 0 c 1 3
nod /dev/watchdog 0600 0 0 c 10 130
dir /proc 0755 0 0
dir /sys 0755 0 0
dir /config 0755 0 0
file /init $out/init 0755 0 0
LIST
if [[ -n "$module" ]]; then
    cat >> "$out/ramdisk.files" <<LIST
dir /lib 0755 0 0
file /lib/$module_name.ko $(realpath "$module") 0644 0 0
LIST
fi
if [[ $module_name == simpledrm ]]; then
    printf '%s\n' 'nod /dev/card0 0600 0 0 c 226 0' >> "$out/ramdisk.files"
fi
"$kernel_out/usr/gen_init_cpio" -t 0 "$out/ramdisk.files" | gzip -n -9 > "$out/ramdisk.gz"
uv run python "$tools/unpack_bootimg.py" --boot_img "$reference" --out "$out/reference" \
    --format=mkbootimg -0 > "$out/reference.args"
mapfile -d '' -t args < "$out/reference.args"
for ((i = 0; i < ${#args[@]}; i++)); do
    case "${args[i]}" in
        --kernel) args[i + 1]="$kernel" ;;
        --ramdisk) args[i + 1]="$out/ramdisk.gz" ;;
        --dtb) args[i + 1]="$dtb" ;;
        --cmdline) args[i + 1]+=" rdinit=/init ignore_loglevel panic=10${extra_cmdline:+ $extra_cmdline}" ;;
    esac
done

uv run python "$tools/mkbootimg.py" "${args[@]}" -o "$out/boot.img"
read -r salt _ < <(sha256sum "$kernel")
"$avb" add_hash_footer --image "$out/boot.img" --partition_name boot --partition_size 33554432 \
    --algorithm SHA256_RSA2048 --key "$key" --salt "$salt"
"$avb" verify_image --image "$out/boot.img" --key "$key" > "$out/avb.txt"
uv run python "$tools/unpack_bootimg.py" --boot_img "$out/boot.img" --out "$out/check" > "$out/header.txt"
cmp "$out/check/kernel" "$kernel"
cmp "$out/check/ramdisk" "$out/ramdisk.gz"
cmp "$out/check/dtb" "$dtb"
(cd "$out" && sha256sum boot.img ramdisk.gz init check/kernel check/dtb > SHA256SUMS)
