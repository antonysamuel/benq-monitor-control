#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
version="$(tr -d '[:space:]' < "$repo_root/VERSION")"
mkdir -p "$repo_root/build"
work_dir="$(mktemp -d "$repo_root/build/rpm.XXXXXX")"
trap 'rm -rf "$work_dir"' EXIT
top_dir="$work_dir/rpmbuild"
mkdir -p "$top_dir/SOURCES" "$top_dir/BUILD" "$top_dir/BUILDROOT" \
    "$top_dir/RPMS" "$top_dir/SRPMS"

git -c "safe.directory=$repo_root" -C "$repo_root" archive --format=tar \
    --prefix="benq-monitor-control-${version}/" HEAD |
    gzip -n > "$top_dir/SOURCES/benq-monitor-control-${version}.tar.gz"
rpmbuild -bb --define "_topdir $top_dir" \
    "$repo_root/packaging/rpm/benq-monitor-control.spec"

architecture="$(rpm --eval '%{_arch}')"
dist_suffix="$(rpm --eval '%{?dist}')"
source_package="$top_dir/RPMS/$architecture/benq-monitor-control-${version}-1${dist_suffix}.${architecture}.rpm"
output="$repo_root/packaging/benq-monitor-control-${version}-1-x86_64.rpm"
install -Dm644 "$source_package" "$output"
printf 'Built %s\n' "$output"