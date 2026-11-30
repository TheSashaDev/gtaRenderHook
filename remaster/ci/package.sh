#!/usr/bin/env bash
# Assemble the non-commercial GTA SA remaster drop.  This script never copies
# game/Rockstar data; it only copies build products and repository-owned code.
set -uo pipefail

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
REPO_ROOT="${PACKAGE_REPO_ROOT:-$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)}"
ARTIFACT_ROOT="${PACKAGE_ARTIFACT_ROOT:-$REPO_ROOT/artifacts/gtasa}"
PLUGIN_ROOT="${PACKAGE_PLUGIN_ROOT:-$REPO_ROOT/build/artifacts}"
OUT_ROOT="${PACKAGE_OUTPUT:-$REPO_ROOT/artifacts/gtasa}"
PACKAGING_ROOT="${PACKAGE_PACKAGING_ROOT:-$SCRIPT_DIR/../packaging}"
TOOLS_ROOT="$REPO_ROOT/remaster/tools"

# These names are the upstream gtaRenderHook target names and the remaster
# module CI output names.  PACKAGE_* overrides make Linux dry-runs possible.
DRIVER_NAME="${PACKAGE_DRIVER_NAME:-gta_sa_render_driver.exe}"
HOOK_NAME="${PACKAGE_HOOK_NAME:-gta_sa_render_hook.asi}"
VALIDATOR_NAME="${PACKAGE_VALIDATOR_NAME:-glslangValidator.exe}"
SHADER_PATHS_FILE="${PACKAGE_SHADER_PATHS:-$REPO_ROOT/remaster/ci/shader-paths.txt}"

copied=""
missing=""
warnings=""
expected=""
record_expected() { expected="$expected\n  $1"; }
record_copied() { copied="$copied\n  $1"; }
record_missing() { missing="$missing\n  $1"; }
record_warning() { warnings="$warnings\n  $1"; }

say_summary() {
  echo "=== package assembly report ==="
  echo "output: $OUT_ROOT"
  printf 'expected artifacts:%b\n' "${expected:- none}"
  printf 'copied/generated:%b\n' "${copied:- none}"
  printf 'missing:%b\n' "${missing:- none}"
  printf 'warnings:%b\n' "${warnings:- none}"
}
fail_after_report() { say_summary; echo "package.sh: FAILED" >&2; return 1; }

copy_one() {
  src="$1"; dst="$2"
  record_expected "$src"
  if [ -f "$src" ]; then
    mkdir -p "$(dirname -- "$dst")"
    cp "$src" "$dst"
    record_copied "${dst#$OUT_ROOT/}"
  else
    record_missing "$src"
  fi
}
copy_tree() {
  src="$1"; dst="$2"
  record_expected "$src/"
  if [ -d "$src" ]; then
    mkdir -p "$dst"
    # cp -R is available in Git Bash and avoids cp -a's platform differences.
    cp -R "$src/." "$dst/"
    record_copied "${dst#$OUT_ROOT/}/"
  else
    record_missing "$src/"
  fi
}

find_first() {
  # Print the first existing file among arguments, without requiring GNU find.
  for p in "$@"; do [ -f "$p" ] && { printf '%s\n' "$p"; return 0; }; done
  return 1
}

verify_shader_tree() {
  if [ ! -f "$SHADER_PATHS_FILE" ]; then
    echo "package.sh: FATAL: shader path inventory is missing: $SHADER_PATHS_FILE" >&2
    return 1
  fi
  python3 - "$OUT_ROOT" "$SHADER_PATHS_FILE" <<'PYVERIFY'
import pathlib, re, sys
root = pathlib.Path(sys.argv[1]); inventory = pathlib.Path(sys.argv[2])
paths = [line.strip() for line in inventory.read_text(encoding="utf-8").splitlines()
         if line.strip() and not line.lstrip().startswith("#")]
missing = [p for p in paths if not (root / p).is_file()]
include_errors = []
for path in sorted((root / "shaders").rglob("*")):
    if not path.is_file() or path.suffix.lower() not in {".comp", ".vert", ".frag", ".rgen", ".rmiss", ".rchit", ".rahit", ".glsl", ".h"}:
        continue
    for match in re.finditer(r"^\s*#\s*include\s+([\"])([^\"]+)\1", path.read_text(encoding="utf-8", errors="replace"), re.M):
        include = pathlib.PurePosixPath(match.group(2))
        resolved = (path.parent / pathlib.Path(*include.parts)).resolve()
        try:
            resolved.relative_to((root / "shaders").resolve())
        except ValueError:
            include_errors.append(f"{path.relative_to(root)} includes outside shaders/: {include}")
            continue
        if not resolved.is_file():
            include_errors.append(f"{path.relative_to(root)} -> missing include {include}")
if missing:
    print("package.sh: missing C++ shader paths:", *missing, sep="\n  ", file=sys.stderr)
if include_errors:
    print("package.sh: unresolved shader includes:", *include_errors, sep="\n  ", file=sys.stderr)
if missing or include_errors:
    raise SystemExit(1)
print(f"shader-path gate: PASS ({len(paths)} C++ paths; relative includes resolve)")
PYVERIFY
}

verify_package_policy() {
  python3 - "$OUT_ROOT" <<'PYPOLICY'
import pathlib, re, sys
root = pathlib.Path(sys.argv[1])
forbidden = re.compile(r"^(gta(?:3|_sa|_vc)?\.exe|.*\.(img|dat|ipl|ide|col|dff|txd|cs|wav|mp3|ogg)|\.git(?:$|[./])|.*(?:agent|tool_response).*)$", re.I)
violations = []
for path in root.rglob("*"):
    rel = path.relative_to(root).as_posix()
    if forbidden.match(path.name) or ".git/" in rel or "/tool_responses/" in rel:
        violations.append(rel)
if violations:
    print("package.sh: forbidden Rockstar/agent artifacts:", *sorted(violations), sep="\n  ", file=sys.stderr)
    raise SystemExit(1)
print("package policy gate: PASS (no Rockstar or agent artifacts)")
PYPOLICY
}

copy_tool() {
  name="$1"
  required="${2:-1}"
  src="$TOOLS_ROOT/$name"
  dst="$OUT_ROOT/tools/$name"
  if [ ! -d "$src" ]; then
    if [ "$required" = 1 ]; then record_missing "$src/"; else record_warning "optional Python tool $name is absent"; fi
    return
  fi
  # Most tools contain a same-named import package. saproc is a flat package
  # root, so preserve its source shape while keeping tools/<name>/ stable.
  if [ -d "$src/$name" ]; then
    copy_tree "$src/$name" "$dst/$name"
  else
    mkdir -p "$dst"
    for py in "$src"/*.py; do [ -f "$py" ] && copy_one "$py" "$dst/$(basename -- "$py")"; done
  fi
  if [ "$name" = sapipe ] && [ -d "$src/satxd" ]; then copy_tree "$src/satxd" "$dst/satxd"; fi
  for data in "$src"/*.json; do [ -f "$data" ] || continue; copy_one "$data" "$dst/$(basename -- "$data")"; done
  [ -f "$src/README.md" ] && copy_one "$src/README.md" "$dst/README.md"
}

write_plugin_defaults() {
  # These defaults are deliberately adjacent to the ASIs: each plugin obtains
  # its path from GetModuleFileNameA and never reads remaster/*.ini.
  copy_one "$PACKAGING_ROOT/remaster_anim.ini" "$OUT_ROOT/plugins/remaster_anim.ini"
  copy_one "$REPO_ROOT/remaster/entity-culling/entity-culling.ini.example" "$OUT_ROOT/plugins/entity-culling.ini"
  copy_one "$PACKAGING_ROOT/telemetry.ini" "$OUT_ROOT/plugins/telemetry.ini"
  if [ -f "$REPO_ROOT/remaster/lodfix/lodfix.ini" ]; then
    copy_one "$REPO_ROOT/remaster/lodfix/lodfix.ini" "$OUT_ROOT/plugins/lodfix.ini"
  else
    copy_one "$PACKAGING_ROOT/lodfix.ini" "$OUT_ROOT/plugins/lodfix.ini"
  fi
}

hash_manifest() {
  python3 - "$OUT_ROOT" <<'PY'
import hashlib, os, sys
root=sys.argv[1]
rows=[]
for base, dirs, files in os.walk(root):
    dirs.sort(); files.sort()
    for name in files:
        rel=os.path.relpath(os.path.join(base,name), root).replace(os.sep,'/')
        if rel == 'MANIFEST.txt':
            continue
        p=os.path.join(root, rel)
        h=hashlib.sha256()
        with open(p,'rb') as f:
            for b in iter(lambda:f.read(1024*1024), b''): h.update(b)
        rows.append(f'{h.hexdigest()}  {rel}')
with open(os.path.join(root,'MANIFEST.txt'),'w',encoding='utf-8',newline='\n') as f:
    f.write('# SHA-256 manifest (MANIFEST.txt is intentionally not self-hashed)\n')
    f.write('\n'.join(rows)+'\n')
PY
  record_copied "MANIFEST.txt"
}

assemble_package() {
  # renderer.sh intentionally uses artifacts/gtasa as both CMake's destination
  # and the workflow upload path. Snapshot that input before cleaning the final
  # drop, otherwise rm -rf would erase the driver and shader tree.
  snapshot=""
  if [ "$ARTIFACT_ROOT" = "$OUT_ROOT" ] && [ -d "$ARTIFACT_ROOT" ]; then
    snapshot="$(mktemp -d "${TMPDIR:-/tmp}/remaster-package.XXXXXX")"
    cp -R "$ARTIFACT_ROOT/." "$snapshot/"
    ARTIFACT_ROOT="$snapshot"
  fi
  # Delete only this generated drop, never the repository or build trees.
  rm -rf "$OUT_ROOT"
  mkdir -p "$OUT_ROOT" "$OUT_ROOT/plugins" "$OUT_ROOT/remaster" "$OUT_ROOT/shaders" "$OUT_ROOT/tools"

  copy_one "$ARTIFACT_ROOT/$DRIVER_NAME" "$OUT_ROOT/$DRIVER_NAME"
  copy_one "$ARTIFACT_ROOT/$HOOK_NAME" "$OUT_ROOT/$HOOK_NAME"
  # Upstream CMake copies shader sources but does not deploy glslangValidator.
  # The renderer invokes this executable beside the driver on first launch.
  if [ ! -f "$ARTIFACT_ROOT/$VALIDATOR_NAME" ]; then
    echo "package.sh: FATAL: required runtime shader compiler is missing: $ARTIFACT_ROOT/$VALIDATOR_NAME" >&2
    record_missing "$ARTIFACT_ROOT/$VALIDATOR_NAME (glslangValidator.exe; required at runtime)"
  else
    copy_one "$ARTIFACT_ROOT/$VALIDATOR_NAME" "$OUT_ROOT/$VALIDATOR_NAME"
  fi
  copy_tree "$ARTIFACT_ROOT/shaders" "$OUT_ROOT/shaders"
  if ! verify_shader_tree; then
    record_missing "shader path/include verification"
  fi

  # Win32 Release modules are placed under plugins/, which is searched by
  # Ultimate ASI Loader and avoids cluttering the game root.
  for asi in "$PLUGIN_ROOT"/*.asi; do
    [ -f "$asi" ] || continue
    copy_one "$asi" "$OUT_ROOT/plugins/$(basename -- "$asi")"
  done
  # The two current plugins are mandatory. Future ASIs may be added without
  # changing this list, but an empty plugin build must never look successful.
  for asi in remaster_anim.asi entity-culling.asi remaster_telemetry.asi remaster_lodfix.asi; do
    [ -f "$OUT_ROOT/plugins/$asi" ] || record_missing "$PLUGIN_ROOT/$asi"
  done
  write_plugin_defaults

  for tool in sapipe satools satex samesh saseams saanim saperf sahlod; do copy_tool "$tool" 1; done
  # Keep sapipe's nested satxd package layout explicit for dry-runs and releases.
  if [ -d "$TOOLS_ROOT/sapipe/satxd" ]; then copy_tree "$TOOLS_ROOT/sapipe/satxd" "$OUT_ROOT/tools/sapipe/satxd"; fi
  copy_tool saproc 0
  # Renderer templates are not consumed by the ASIs but remain available under
  # remaster/ for renderer-side configuration.
  for ini in "$PACKAGING_ROOT/default.ini" "$PACKAGING_ROOT/renderer.ini"; do
    [ -f "$ini" ] || continue
    copy_one "$ini" "$OUT_ROOT/remaster/$(basename -- "$ini")"
  done

  # Native samesh is optional: Python falls back safely when it is absent. The
  # x64 build is the one loadable by the required 64-bit pipeline Python.
  for arch in Win32 x64; do
    native="$(find_first "$PLUGIN_ROOT/samesh_native-$arch.dll" "$PLUGIN_ROOT/tools/samesh_native-$arch.dll" "$REPO_ROOT/build/artifacts/tools/samesh_native-$arch.dll" "$REPO_ROOT/build/artifacts/samesh_native-$arch.dll" "$REPO_ROOT/build/artifacts/samesh_native-${arch,,}.dll" || true)"
    if [ -n "$native" ]; then
      copy_one "$native" "$OUT_ROOT/tools/$(basename -- "$native")"
      if [ "$arch" = x64 ]; then
        mkdir -p "$OUT_ROOT/tools/samesh/samesh/_native"
        copy_one "$native" "$OUT_ROOT/tools/samesh/samesh/_native/samesh_native.dll"
      fi
    else
      record_warning "optional samesh_native-$arch.dll was not found; samesh uses the Python fallback"
    fi
  done

  copy_one "$PACKAGING_ROOT/run_pipeline.bat" "$OUT_ROOT/tools/run_pipeline.bat"
  copy_one "$PACKAGING_ROOT/run_pipeline.ps1" "$OUT_ROOT/tools/run_pipeline.ps1"
  copy_one "$PACKAGING_ROOT/INSTALL.md" "$OUT_ROOT/INSTALL.md"
  copy_one "$PACKAGING_ROOT/INSTALL_RU.md" "$OUT_ROOT/INSTALL_RU.md"
  # Keep the packaged configuration reference tied to the source-controlled
  # renderer defaults, and ship a known-safe first-launch preset.
  copy_one "$REPO_ROOT/remaster/docs/CONFIG.md" "$OUT_ROOT/CONFIG.md"
  copy_one "$PACKAGING_ROOT/rh_config.safe.json" "$OUT_ROOT/remaster/rh_config.safe.json"

  if ! verify_package_policy; then
    record_missing "package policy verification"
  fi
  version="$(cd "$REPO_ROOT" 2>/dev/null && git describe --always 2>/dev/null || echo unknown)"
  printf '%s\n' "$version" > "$OUT_ROOT/VERSION"
  record_copied "VERSION"
  hash_manifest

  say_summary
  if [ -n "$missing" ]; then
    [ -n "$snapshot" ] && rm -rf "$snapshot"
    echo "package.sh: required inputs are missing" >&2
    return 1
  fi
  [ -n "$snapshot" ] && rm -rf "$snapshot"
  echo "PACKAGE OK: $OUT_ROOT"
  return 0
}

main() {
  only=0
  [ "${1:-}" = "--assemble-only" ] && only=1
  if [ "$only" -eq 0 ] && [ "${PACKAGE_SKIP_BUILD:-0}" != 1 ]; then
    echo "=== Win32 Release remaster plugins ==="
    if ! bash "$REPO_ROOT/remaster/ci/msvc.sh" Win32 Release; then
      echo "package.sh: msvc plugin build failed" >&2
      say_summary
      return 1
    fi
    # Build x64 only for the native samesh tool; ordinary packaging remains quick.
    native_source=0
    if [ -d "$REPO_ROOT/remaster/tools" ]; then
      if grep -R -q "samesh_native" "$REPO_ROOT/remaster/tools" 2>/dev/null; then native_source=1; fi
    fi
    if [ "$native_source" -eq 1 ]; then
      echo "=== x64 Release native tools ==="
      if ! bash "$REPO_ROOT/remaster/ci/msvc.sh" x64 Release; then
        echo "package.sh: x64 native-tool build failed" >&2
        say_summary
        return 1
      fi
    fi
  fi
  assemble_package
}

[ "${BASH_SOURCE[0]}" = "$0" ] && main "$@"
