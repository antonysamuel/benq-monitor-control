#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
version="$(tr -d '[:space:]' < "$repo_root/VERSION")"
architecture="$(dpkg --print-architecture)"
if [[ "$architecture" != amd64 ]]; then
    printf 'Only amd64 packages are currently supported (found %s).\n' "$architecture" >&2
    exit 1
fi

mkdir -p "$repo_root/build"
work_dir="$(mktemp -d "$repo_root/build/deb.XXXXXX")"
trap 'rm -rf "$work_dir"' EXIT
package_root="$work_dir/package"

(
    cd "$work_dir"
    qmake6 "$repo_root/benq-monitor-control.pro"
    make -j"${JOBS:-$(nproc)}"
)

install -Dm755 "$work_dir/benq-monitor-control" "$package_root/usr/bin/benq-monitor-control"
ln -s benq-monitor-control "$package_root/usr/bin/ew270q-control"
install -Dm644 "$repo_root/data/benq-monitor-control.desktop" \
    "$package_root/usr/share/applications/benq-monitor-control.desktop"
install -Dm644 "$repo_root/LICENSE" \
    "$package_root/usr/share/doc/benq-monitor-control/copyright"
install -Dm644 "$repo_root/packaging/debian/control.in" "$package_root/DEBIAN/control"
sed -i "s/@VERSION@/$version/" "$package_root/DEBIAN/control"
printf '\n' >> "$package_root/DEBIAN/control"

output="$repo_root/packaging/benq-monitor-control_${version}_${architecture}.deb"
dpkg-deb --build --root-owner-group "$package_root" "$output"
printf 'Built %s\n' "$output"