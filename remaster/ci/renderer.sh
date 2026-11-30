#!/usr/bin/env bash
# Configures and builds the SA renderer the same way upstream's
# .github/workflows/cmake.yml does (x64 render driver, x86 render hook).
# Expects the Vulkan SDK and vcpkg dependencies to be installed already.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
ws="${GITHUB_WORKSPACE:-$PWD}"
BUILD_TYPE="${BUILD_TYPE:-RelWithDebInfo}"
flags='/DWIN32 /D_WINDOWS /std:c++latest /W0 /WX- /GR /EHsc /MT'
cmake -E make_directory "$ws/build/x64" "$ws/build/x86" "$ws/artifacts/gta3" "$ws/artifacts/gtavc" "$ws/artifacts/gtasa"
common=(-G 'Visual Studio 18 2026' -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
        -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DCMAKE_CXX_FLAGS="$flags"
        -DBUILD_32BIT_LIBS=ON -DGTA_3_FOLDER="$ws/artifacts/gta3/" -DGTA_VC_FOLDER="$ws/artifacts/gtavc/"
        -DGTA_SA_FOLDER="$ws/artifacts/gtasa/")

echo "=== configure x64 ==="
cmake -S "$ws" -B "$ws/build/x64" -A x64 "${common[@]}" -DARCH_64BIT=ON -DVCPKG_TARGET_TRIPLET=x64-windows-static
echo "=== build x64 render driver ==="
cmake --build "$ws/build/x64" --config "$BUILD_TYPE" --parallel --target gta_sa_render_driver -- /p:TreatWarningsAsErrors=false
echo "=== configure x86 ==="
cmake -S "$ws" -B "$ws/build/x86" -A Win32 "${common[@]}" -DVCPKG_TARGET_TRIPLET=x86-windows-static
echo "=== build x86 render hook ==="
cmake --build "$ws/build/x86" --config "$BUILD_TYPE" --parallel --target gta_sa_render_hook -- /p:TreatWarningsAsErrors=false
# Upstream CMake's resource helper copies shaders but does not copy the
# executable used by VulkanShader.cpp. Stage the SDK validator explicitly so
# the first runtime shader compile cannot depend on PATH.
validator="$VULKAN_SDK/Bin/glslangValidator.exe"
if [ ! -f "$validator" ]; then
  echo "renderer.sh: FATAL: Vulkan SDK validator not found: $validator" >&2
  exit 1
fi
cp "$validator" "$ws/artifacts/gtasa/glslangValidator.exe"
echo "Staged runtime shader compiler: $ws/artifacts/gtasa/glslangValidator.exe"
echo "RENDERER BUILD OK"
