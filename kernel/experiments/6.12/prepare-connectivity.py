"""Prepare the pinned MediaTek MT6768 connectivity modules for external Kbuild."""

from argparse import ArgumentParser
from ast import literal_eval
from pathlib import Path
import re
from shutil import copytree


def ddk_target(path: Path, target: str) -> str:
    text = (path / "BUILD.bazel").read_text()
    return text.split(f'name = "{target}",', 1)[1].split("\ndefine_mgk_ddk_ko(", 1)[0]


def ddk_list(text: str, key: str) -> list[str]:
    match = re.search(rf"^    {key} = (\[.*?^    \]),?", text, re.M | re.S)
    return literal_eval(match[1]) if match else []


def write_kbuild(
    path: Path, module: str, sources: list[str], flags: list[str]
) -> None:
    for source in sources:
        if not source.endswith(".c") or not (path / source).is_file():
            raise ValueError(f"Missing module input {path / source}")
    objects = " ".join(source.removesuffix(".c") + ".o" for source in sources)
    (path / "Kbuild").write_text(
        f"obj-m += {module}.o\n{module}-y := {objects}\n"
        f"ccflags-y += {' '.join(flags)}\n"
    )


def ddk_module(
    path: Path,
    target: str,
    module: str,
    sources: tuple[str, ...] = (),
    includes: tuple[str, ...] = (),
    defines: tuple[str, ...] = (),
) -> None:
    text = ddk_target(path, target)
    vendor = "$(DEVICE_MODULES_PATH)/drivers/misc/mediatek"
    flags = [
        f"-I{vendor}/include",
        f"-I{vendor}/include/mt-plat",
        "-I$(DEVICE_MODULES_PATH)/include",
        "-I$(src)",
        *(f"-I$(src)/{item}" for item in ddk_list(text, "includes")),
        *includes,
        *(f"-D{item}" for item in (*ddk_list(text, "local_defines"), *defines)),
    ]
    write_kbuild(path, module, [*ddk_list(text, "srcs"), *sources], flags)


def prepare(vendor_tree: Path, stage: Path) -> None:
    connection = Path("vendor/mediatek/kernel_modules/connectivity")
    root = stage / connection
    copytree(vendor_tree / connection, root, symlinks=True)
    devices = vendor_tree / "kernel/kernel_device_modules-6.12/drivers/misc/mediatek"
    copytree(devices / "connectivity", root / "connadp", symlinks=True)
    copytree(devices / "btif", root / "btif", symlinks=True)

    common = root / "common"
    wmt_target = ddk_target(common, "wmt_drv")
    wmt_flags = tuple(flag for flag in ddk_list(wmt_target, "copts") if flag.startswith("-I"))
    wmt_headers = tuple(f"-I{common}/{item}" for item in ddk_list(wmt_target, "includes"))
    ddk_module(
        common,
        "wmt_drv",
        "wmt_drv",
        ("common_main/platform/mt6768.c", "common_main/platform/mt6768_dbg.c"),
        (*wmt_flags, "-include $(src)/wmt_def.h"),
        ("CONFIG_MTK_COMBO_CHIP_CONSYS_6768=1",),
    )
    ddk_module(
        root / "bt/mt66xx/wmt",
        "wmt",
        "bt_drv_connac1x",
        includes=(*wmt_headers, "-I$(src)/../include", "-I$(src)/../include/btif"),
    )
    ddk_module(
        root / "gps/gps_stp",
        "gps_drv_stp",
        "gps_drv_stp",
        includes=(
            *wmt_headers,
            "-I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/connectivity/common",
        ),
    )
    ddk_module(
        root / "wlan/adaptor/build/connac1x",
        "wmt_chrdev_wifi",
        "wmt_chrdev_wifi",
        includes=wmt_headers,
    )

    # These targets use the same source lists as their DDK variants.
    vendor_include = "-I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek"
    write_kbuild(
        root / "connadp",
        "connadp",
        ddk_list(ddk_target(root / "connadp", "connadp"), "srcs"),
        [
            "-I$(src)/common", "-I$(src)/power_throttling",
            "-I$(srctree)", "-I$(srctree)/drivers/mmc/core",
            f"{vendor_include}/include/mt-plat", f"{vendor_include}/power_throttling",
        ],
    )
    write_kbuild(
        root / "btif",
        "btif_drv",
        ddk_list(ddk_target(root / "btif", "btif_drv"), "srcs"),
        [
            "-I$(src)/common/inc", "-I$(src)/common/plat_inc",
            "-DBTIF_DBG_SUPPORT=0", f"{vendor_include}/include/mt-plat",
        ],
    )
    fem_target = ddk_target(root / "connfem", "connfem")
    write_kbuild(
        root / "connfem",
        "connfem",
        ddk_list(fem_target, "srcs"),
        ["-I$(src)/include", *(f"-D{item}" for item in ddk_list(fem_target, "local_defines"))],
    )

    wifi = root / "wlan/core/gen4m"
    (wifi / "Kbuild").write_text((wifi / "Kbuild.6768").read_text())
    wifi_build = wifi / "Kbuild.main"
    old = "ccflags-y += -DOPLUS_FEATURE_WIFI_PWR_LMT\n"
    text = wifi_build.read_text()
    if text.count(old) != 1:
        raise ValueError("Unexpected OPLUS project table rule in gen4m")
    wifi_build.write_text(
        text.replace(old, "# The onn uses the generic MediaTek country path.\n")
    )
    (root / "Kbuild").write_text(
        "obj-m += common/ bt/mt66xx/wmt/ gps/gps_stp/\n"
        "obj-m += wlan/adaptor/build/connac1x/ wlan/core/gen4m/\n"
        "obj-m += connadp/ btif/ connfem/\n"
    )


def main() -> None:
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("vendor_tree", type=Path, help="Pinned OPPO vendor modules checkout")
    parser.add_argument("stage", type=Path, help="New output directory")
    args = parser.parse_args()
    if args.stage.exists():
        parser.error("stage must be a new directory")
    prepare(args.vendor_tree.resolve(), args.stage.resolve())


if __name__ == "__main__":
    main()
