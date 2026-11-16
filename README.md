# Initial framework target

`lineage_100135925-ap2a-userdebug` derives from the unmodified LOS 21 ARM64 GSI
product, with stock density 160 and only the required extra VNDK 31 snapshot.
Its role is a bounded framework compatibility experiment before a native port.
It builds no replacement kernel, boot, DTBO, recovery, vendor, super, or OTA.
The generic board retains ARM64 plus 32-bit ARM userspace support.

**Not ready to flash.** Android's product configuration now evaluates this
target, but the current source checkout is deliberately partial. Full Soong
module analysis, VINTF, SELinux semantics,
native library dependencies, partition capacity and on-device behavior still
need validation. A GNU Make smoke check alone is not Android build validation.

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
Source closure remains incremental until the actual image build completes.

The sync helper applies tracked Git non-cone patterns to unused VNDK snapshot
versions. Their genuine root module definitions, ARM64 library-list text and
licenses satisfy upstream APEX metadata; unrelated old shared libraries are
excluded. VNDK31 keeps its real libraries. The same guarded selector keeps the
Google API client's declared Python code and omits its unused discovery JSON.
Standalone uninstalled test directories use recorded native sparse scopes;
required runtime definitions remain unchanged. Run `uv run
scripts/apply-source-selections.py --check-only` to check this source boundary.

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

The build wrapper defaults to four parallel jobs. Set `ONN_BUILD_JOBS` to a
positive integer to change it. With the measured 12-CPU host and available RAM,
the initial compilation uses `ONN_BUILD_JOBS=6 NINJA_HIGHMEM_NUM_JOBS=2
scripts/build-framework.sh --stock-spl-compat` to limit memory-heavy jobs.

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
