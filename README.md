# Retained-vendor Wi-Fi tablet target

`lineage_100135925-ap2a-userdebug` builds LOS 21 with the upstream Wi-Fi tablet
configuration, explicit tablet characteristics, stock density160 and the
required extra VNDK31 snapshot. The generic ARM64 framework layout is retained:
product and system_ext are bundled inside system, with stock vendor retained.
The same image layout can be installed physically; it does not require DSU.
It builds no replacement kernel, boot, DTBO, recovery, vendor, super, or OTA.
The generic board retains ARM64 plus 32-bit ARM userspace support.

**Hardware bring-up is incomplete.** The selective checkout now produces a
system image that passes offline AVB, filesystem, VINTF and examined vendor ABI
checks. Two later device-specific images booted through DSU, with real camera,
audio, sensor, hardware-codec and TEE data flow. The tablet-configured image has
completed native boot from physical system_a with stock boot/kernel/vendor
retained; mounted system backing is traced to physical super and DSU is inactive.
A stock Downloads database-version incompatibility needs the narrowly guarded
[compatibility patch](patches/downloads-stock-schema.patch); its nine production
helper fixture controls pass, while installation acceptance remains pending
until the rebuilt provider runs against preserved userdata. Complete hardware
acceptance remains unverified. See [current results](../../../../PROGRESS.md).

A temporary DSU-only init probe records stage markers under
`/metadata/gsi/dsu/onn-stage-probe-20261117b/`. It does not run during a normal
(non-DSU) boot. It adds no reboot/panic action or policy exception. See the
[probe experiment](../../../../docs/experiments/2026-11-17-dsu-stage-probe.md)
for the retrieval method and the limits of absent markers. A scoped temporary
init source patch records before/handler-return markers during post-fs and
late-fs only when that DSU directory exists. Remove both diagnostics once
reliable guest logging is established.

The inherited GSI merges product/system_ext into system and installs a skip-mount
configuration. That differs from stock's split framework partitions and loses
OEM framework services/policy unless explicitly accounted for. See
[boundary audit](../../../../docs/framework-boundary.md) and
[first experiment](../../../../docs/experiments/2026-11-15-los21-framework.md).
Do not copy arbitrary stock framework JARs or alter vendor target level to hide
compatibility failures. No permissive policy, replacement HAL, kernel patch,
or stock binary is included here.

Use `scripts/sync-sources.sh` from the project root to reproduce the selective framework
build checkout and link this subtree into `workspace/lineageos/device/onn/100135925`.
Add explicitly named projects only when a concrete dependency requires them.
The upstream manifest itself is fixed by `scripts/upstream-manifest-revision.txt`;
project pins and sparse selections must be reviewed together before changing it.
This avoids branch updates changing project identities during an incremental build.
The selected sources have completed system image builds; add sources only for
an actual new dependency.

The sync helper applies tracked Git non-cone patterns to unused VNDK snapshot
versions. Their genuine root module definitions, ARM64 library-list text and
licenses satisfy upstream APEX metadata; unrelated old shared libraries are
excluded. VNDK31 keeps its real libraries. The same guarded selector keeps the
Google API client's declared Python code and omits its unused discovery JSON.
Standalone uninstalled test directories use recorded native sparse scopes;
required runtime definitions remain unchanged. Run `uv run
scripts/apply-source-selections.py --check-only` to check this source boundary. The sync
helper also replays exact native cone paths for reused worktrees; run `uv run
scripts/apply-native-source-selections.py --check-only` to verify those scopes.
Changing a native scope refuses dirty sources; already matching scopes are left
untouched, including separately verified source patches.
The prebuilt miscellaneous-tools project uses a mixed selection: all tracked
native source directories plus four exact original license files. This keeps
required legal metadata without downloading unused macOS tools; the same
`apply-source-selections.py --check-only` command verifies their original bytes.

The hardware-interface selection also keeps 22 original root-only DRM files
alongside the DRM runtime and API directories. This excludes six isolated,
uninstalled DRM VTS subtrees whose data dependencies require proprietary test
prebuilts. All other selected Blueprint files and DRM HAL sources are preserved;
the same source-selection check verifies the exact original interface files.

The framework mixed selection also omits eight jointly isolated legacy
multidex test directories. Product/debug, external source and build-registry
consumer audits cover their ten uninstalled modules; all 816 other selected
framework Blueprint files remain byte-identical.

Inherited AVF declarations also require two sets of Microdroid guest inputs.
The sync helper fetches project metadata first and prepares exact-file Git
checkouts before its local checkout step. Each guest project keeps its original
Blueprint declaration, kernel and two modules; unrelated physical-kernel/debug
images and modules remain unhydrated. These inputs do not change this device's
stock boot/kernel selection. The source checker verifies their original bytes.

Run `scripts/check-product-config.sh` from the project root for actual Android
dumpvars without automatic source fetching. The sync helper generates a small
workspace-only `device/onn/AndroidProducts.mk` adapter to discover this linked
product. Keep global `ALLOW_BP_UNDER_SYMLINKS` unset: enabling it discovers the
upstream `build/tools` directory twice and causes duplicate modules. When the
image-build source closure is available, use the branch's release name:

```sh
cd workspace/lineageos
unset ALLOW_BP_UNDER_SYMLINKS
export KEEP_VNDK=true
source build/envsetup.sh
lunch lineage_100135925-ap2a-userdebug
```

The optional `--stock-spl-compat` argument on `scripts/check-product-config.sh`
and `scripts/build-framework.sh` selects `onn_stock_spl` and keeps outputs in
`out-stock-spl`, separate from the default `ap2a` / `out`. This profile retains
the stock `2025-03-05` framework security patch value for Trustonic compatibility
experiments. It does not establish safe userdata rollback or boot compatibility.
For the equivalent direct workflow, export `OUT_DIR=out-stock-spl` before
`source build/envsetup.sh`, then lunch `lineage_100135925-onn_stock_spl-userdebug`.
Keep `KEEP_VNDK=true` exported before either lunch target.

The target packages the genuine current platform VNDK APEX as well as the
retained vendor31 snapshot. The selected release declares product VNDK35;
omitting its APEX reproduces an early linker-config generator abort. Do not
substitute vendor31 for that product declaration. Before a trial, run
`scripts/check-vndk-packages.py` with the current property, software-image and
APEX validation records, then regenerate the modeled bootstrap namespaces
with the real host linkerconfig. The package gate requires every examined
container to have matching independent validation and checks both declared
VNDK versions against manifest identities. The exact build/make patch keeps
the current APEX on system when vendor-image construction is explicitly false;
its automatic on_vendor override would otherwise remove it from this image.
Library-list/ABI checks and normal vendor-building configurations are retained.
These checks do not prove runtime activation. See [the offline failure record](../../../docs/experiments/2026-11-17-dsu-mount-probe.md).

The build wrapper defaults to four parallel jobs. Set `ONN_BUILD_JOBS` to a
positive integer to change it. With the measured 12-CPU host and available RAM,
the initial compilation uses `ONN_BUILD_JOBS=6 NINJA_HIGHMEM_NUM_JOBS=2
scripts/build-framework.sh --stock-spl-compat` to limit memory-heavy jobs.

Before building an image, apply the reviewed source patches:

```sh
uv run scripts/source_patches.py --apply
uv run scripts/source_patches.py --check --require-applied
```

The guard changes only Android tune2fs main, before option parsing/device open.
It recognizes the two retained physical userdata by-name spellings as the final
device argument, matching the retained action, and permits them only with
explicit `ro.gsid.image_running=0`; guest, absent, unreadable or invalid state
refuses. Other paths delegate unchanged. It does not cover other argument
layouts, physical aliases or executables. The device system_ext policy adds only
fsck's read access to the guest-state property. Actual Android compilation,
generated policy/labels and image executable provenance remain required.

The second patch disables only the optional upstream `checkinput` refactoring
aggregate. Its full dependency list and all production input declarations remain
unchanged. This selective checkout does not provide `m checkinput`; individual
test modules can still be built after selecting their sources. Strict missing
dependency, required-module and neverallow checks remain enabled.

The patch manifest fixes each source revision, patch bytes and complete original/
patched file hashes. The helper refuses unrelated/staged/untracked source work;
pinning accepts only the exact reviewed patches. Revert the owned patches with
`uv run scripts/source_patches.py --revert` before source sync, then reapply
after revision review. The image wrapper checks the applied state without
changing sources. Native host controls tested real upstream main and libraries
with a test-only property stub and an open trap: 14 no-open refusals, two trapped
normal-state delegations and two successful synthetic ext4 updates. This does
not establish Android property/policy or actual userdata behavior.

The inherited compliance-GSI debug-policy setting emits a warning for this
device-specific product name. Source review shows it installs an extra
userdebug platform CIL copy and enables a guarded search path requiring
`INIT_FORCE_DEBUGGABLE=true` plus unlocked state. It does not itself select
permissive SELinux. Keep it unchanged for this initial userdebug GSI experiment;
revisit the compliance-only option for a native/release target. Compiled policy
and enforcing runtime behavior still require validation; see
`artifacts/debug-policy-review-20261116/record.json` in the project root.

The adapter covers current Make product/board files; this device tree currently
has no Android.bp. Adding device-local Soong modules will need explicit source
discovery integration, without enabling traversal of every upstream symlink.

After a compatibility image exists, run the read-only AVB/capacity gate:

```sh
uv run scripts/check-system-image.py \
    --image workspace/lineageos/out-stock-spl/target/product/100135925/system.img \
    --output artifacts/candidate-system-audit
```

This uses the pinned upstream sparse/AVB parser and real hashtree verification.
It checks expanded size against the original-layout limit while preserving
other extents, system-only descriptors, flags, OS and SPL. It requires the
expected signed GSI algorithm by default. The unsigned stock control passed
only with explicit `--expected-algorithm NONE`; that exception is not a
candidate signing configuration. The tool writes evidence and a symlink only.
Signing-key trust, live allocation/snapshots, FEC, image filesystem content,
VINTF/policy, userdata rollback and boot/hardware behavior need separate checks.
