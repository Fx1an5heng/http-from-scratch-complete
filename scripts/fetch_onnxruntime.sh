#!/usr/bin/env bash
set -euo pipefail

destination=$(realpath -m "${1:-build/deps/onnxruntime-1.23.2}")
version=1.23.2
sha256=25fe172f7fcdf34f2b5b02c8b997f6b88abc282956849d4af4335af23d0c4e4a
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

case "$(uname -m)" in
    x86_64) arch=x64 ;;
    aarch64) arch=arm64 ;;
    *) echo "ONNX Runtime package requires x86_64 or aarch64" >&2; exit 1 ;;
esac

if [[ $# == 2 ]]; then
    package=$(realpath "$2")
else
    package="$work/onnxruntime.nupkg"
    url="https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/$version/microsoft.ml.onnxruntime.$version.nupkg"
    curl -fsSL --retry 3 --max-time 120 "$url" -o "$package"
fi
printf '%s  %s\n' "$sha256" "$package" | sha256sum --check --status
(
    cd "$work"
    cmake -E tar xf "$package" build/native/include "runtimes/linux-$arch/native" LICENSE ThirdPartyNotices.txt
)
install -d "$destination/include" "$destination/lib" "$destination/licenses"
install -m 0644 "$work/LICENSE" "$work/ThirdPartyNotices.txt" "$destination/licenses"
install -m 0644 "$work"/build/native/include/*.h "$destination/include"
install -m 0644 "$work/runtimes/linux-$arch/native"/libonnxruntime*.so "$destination/lib"
soname=$(readelf -d "$destination/lib/libonnxruntime.so" | sed -n 's/.*SONAME.*\[\(.*\)\].*/\1/p')
if [[ -n "$soname" && "$soname" != libonnxruntime.so ]]; then
    ln -sfn libonnxruntime.so "$destination/lib/$soname"
fi
