#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${project_root}/build/verify"

python3 "${project_root}/tests/verify-public.py"
python3 "${project_root}/tests/verify-plain-text.py"
python3 "${project_root}/tests/verify-mouse.py"
python3 "${project_root}/tests/verify-guide.py"
python3 "${project_root}/tests/test_bring.py"
python3 "${project_root}/tests/verify-directions.py"
python3 "${project_root}/tests/test_backup.py"
python3 "${project_root}/tools/messages.py"

# Builds Split Rock and runs every test, each with a home folder of its own
# inside the build.
generator=()
if command -v ninja >/dev/null 2>&1; then
    generator=(-G Ninja)
fi
cmake -S "${project_root}" -B "${build_dir}" "${generator[@]}" -DCMAKE_BUILD_TYPE=Debug >/dev/null
cmake --build "${build_dir}" --parallel
ctest --test-dir "${build_dir}" --output-on-failure

echo "Split Rock verification passed."
