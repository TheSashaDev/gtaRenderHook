#!/usr/bin/env bash
# Linux dry-run: fake binaries and run only package.sh's assembly path.
set -euo pipefail
HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ROOT="$(CDPATH= cd -- "$HERE/../../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
FAKE="$TMP/repo"; ART="$FAKE/artifacts/gtasa"; OUT="$ART"; PLUG="$FAKE/build/artifacts"; PKG="$TMP/packaging"
mkdir -p "$ART/shaders/engine" "$PLUG" "$FAKE/remaster/entity-culling" "$FAKE/remaster/tools" "$FAKE/remaster/ci" "$FAKE/remaster/docs" "$PKG"
cp "$HERE/shader-paths.txt" "$FAKE/remaster/ci/shader-paths.txt"
printf "# fake config docs\n" > "$FAKE/remaster/docs/CONFIG.md"
printf "{\n  \"Engine\": {}\n}\n" > "$PKG/rh_config.safe.json"
printf 'driver' > "$ART/gta_sa_render_driver.exe"
printf 'hook' > "$ART/gta_sa_render_hook.asi"
printf 'validator' > "$ART/glslangValidator.exe"
printf 'shader' > "$ART/shaders/engine/test.comp"
# Populate every real pass-loaded inventory path. One include exercises the
# relative-include gate.
while IFS= read -r shader; do
  case "$shader" in ''|\#*) continue ;; esac
  mkdir -p "$ART/$(dirname -- "$shader")"
  printf 'shader\n' > "$ART/$shader"
done < "$HERE/shader-paths.txt"
printf '#include \"ddgi_common.glsl\"\nshader\n' > "$ART/shaders/vulkan/engine/ddgi/ddgi_probe_trace.rgen"
printf 'shared\n' > "$ART/shaders/vulkan/engine/ddgi/ddgi_common.glsl"
printf 'anim' > "$PLUG/remaster_anim.asi"
printf 'cull' > "$PLUG/entity-culling.asi"
printf 'telemetry' > "$PLUG/remaster_telemetry.asi"
printf 'lodfix' > "$PLUG/remaster_lodfix.asi"
mkdir -p "$PLUG/tools"
printf 'native32' > "$PLUG/tools/samesh_native-Win32.dll"
printf 'native64' > "$PLUG/tools/samesh_native-x64.dll"
printf '[culling]\nenable=true\nocclusion_enable=false\nminimum_radius_m=15.0\nhidden_frames=3\nray_budget_per_frame=8\nmax_cache_age_frames=12\ndebug_log=false\n' > "$FAKE/remaster/entity-culling/entity-culling.ini.example"
for t in sapipe satools satex samesh saseams saanim saperf sahlod; do mkdir -p "$FAKE/remaster/tools/$t/$t"; printf '__all__=[]\n' > "$FAKE/remaster/tools/$t/$t/__init__.py"; done
mkdir -p "$FAKE/remaster/tools/sapipe/satxd"
mkdir -p "$FAKE/remaster/tools/saproc"; printf '#!/usr/bin/env python3\n' > "$FAKE/remaster/tools/saproc/saproc.py"; printf '__all__=[]\n' > "$FAKE/remaster/tools/sapipe/satxd/__init__.py"
for f in run_pipeline.bat run_pipeline.ps1 INSTALL.md INSTALL_RU.md; do printf '%s\n' "$f" > "$PKG/$f"; done
printf '# fake packaged config\n' > "$PKG/CONFIG.md"
printf '# fake ini\n' > "$PKG/default.ini"
printf '[anim]\ndebug_log=0\n' > "$PKG/remaster_anim.ini"
printf '[telemetry]\nenable=1\n' > "$PKG/telemetry.ini"
printf '[lodfix]\nenable=1\nmode=keep_parent\n' > "$PKG/lodfix.ini"
printf '[renderer]\n' > "$PKG/renderer.ini"
# Git describe may use the real source repository, but all copied inputs are fake.
PACKAGE_REPO_ROOT="$FAKE" PACKAGE_ARTIFACT_ROOT="$ART" PACKAGE_PLUGIN_ROOT="$PLUG" PACKAGE_OUTPUT="$OUT" PACKAGE_PACKAGING_ROOT="$PKG" PACKAGE_SKIP_BUILD=1 PACKAGE_VERSION=testing bash "$HERE/package.sh" --assemble-only
[ -f "$OUT/gta_sa_render_driver.exe" ]
[ -f "$OUT/gta_sa_render_hook.asi" ]
[ -f "$OUT/glslangValidator.exe" ]
[ -f "$OUT/plugins/remaster_anim.asi" ]
[ -f "$OUT/plugins/entity-culling.asi" ]
[ -f "$OUT/plugins/remaster_telemetry.asi" ]
[ -f "$OUT/plugins/remaster_lodfix.asi" ]
[ -f "$OUT/plugins/remaster_anim.ini" ]
[ -f "$OUT/plugins/entity-culling.ini" ]
[ -f "$OUT/plugins/telemetry.ini" ]
[ -f "$OUT/plugins/lodfix.ini" ]
[ -f "$OUT/shaders/engine/test.comp" ]
# Every C++ shader literal must be present in the assembled package.
while IFS= read -r shader; do
  case "$shader" in ''|\#*) continue ;; esac
  [ -f "$OUT/$shader" ] || { echo "missing packaged shader: $shader" >&2; exit 1; }
done < "$HERE/shader-paths.txt"
[ -f "$OUT/CONFIG.md" ]
[ -f "$OUT/remaster/rh_config.safe.json" ]
[ -f "$OUT/tools/sapipe/sapipe/__init__.py" ]
[ -f "$OUT/tools/saperf/saperf/__init__.py" ]
[ -f "$OUT/tools/sahlod/sahlod/__init__.py" ]
[ -f "$OUT/tools/saproc/saproc.py" ]
[ -f "$OUT/tools/sapipe/satxd/__init__.py" ]
[ -f "$OUT/tools/samesh_native-Win32.dll" ]
[ -f "$OUT/tools/samesh_native-x64.dll" ]
[ -f "$OUT/tools/samesh/samesh/_native/samesh_native.dll" ]
[ -f "$OUT/plugins/entity-culling.ini" ]
[ -f "$OUT/MANIFEST.txt" ]
python3 - "$OUT" <<'PY'
import hashlib, pathlib, sys
root=pathlib.Path(sys.argv[1]); rows={}
for line in (root/'MANIFEST.txt').read_text().splitlines():
    if line and not line.startswith('#'):
        h,p=line.split('  ',1); rows[p]=h
assert rows and 'MANIFEST.txt' not in rows
for p,h in rows.items():
    q=root/p
    assert q.is_file(), p
    assert hashlib.sha256(q.read_bytes()).hexdigest()==h, p
PY
# A missing validator must be a hard failure, not a warning.
rm -f "$ART/glslangValidator.exe"
if PACKAGE_REPO_ROOT="$FAKE" PACKAGE_ARTIFACT_ROOT="$ART" PACKAGE_PLUGIN_ROOT="$PLUG" PACKAGE_OUTPUT="$OUT" PACKAGE_PACKAGING_ROOT="$PKG" PACKAGE_SKIP_BUILD=1 bash "$HERE/package.sh" --assemble-only >/dev/null 2>&1; then
  echo 'test-package: missing-validator check unexpectedly passed' >&2
  exit 1
fi
echo 'test-package: PASS'
