#!/usr/bin/env bash
# Builds Remmina's Flatpak (org.remmina.Remmina, the same ID as Flathub's)
# from this checkout and, with UPLOAD=1, uploads it as a bundle to
# s3://<bucket>/flatpak/incoming/, where quine-global/flatpak-repo's publish
# workflow picks it up, signs it into Quine Linux's Flatpak repo
# (flatpak.quineglobal.com) and uploads that. Quine Linux's Central Package
# (our Bazaar) offers ours over Flathub's, and machines that have Flathub's
# are moved to it (quine-linux: flatpak-to-quine-repo).
#
# The manifest is Flathub's (flathub/org.remmina.Remmina at f2c2669, with
# its patches/ and the two shared-modules files it uses), with this
# checkout as Remmina's source. A new Remmina release: take Flathub's
# manifest for it again, onto a new quine-v<version> branch.
#
# Run by .forgejo/workflows/flatpak.yml, once per architecture. On the
# runner it only starts a Fedora container: flatpak-builder needs to run
# privileged (bubblewrap), and the GNOME SDK and build cache live under
# /var/cache/quine-flatpak/ (shared with the other Flatpak builds' SDKs),
# so the next run doesn't download them again; see quine-global/falkon's
# copy of this script for why not podman volumes.
#
# Environment: UPLOAD (1 to upload); MINIO_ENDPOINT, MINIO_BUCKET,
# MINIO_ACCESS_KEY, MINIO_SECRET_KEY (needed only to upload); GITHUB_SHA
# (the commit, for the bundle's name).
set -euo pipefail

UPLOAD="${UPLOAD:-0}"
if [ "$UPLOAD" = 1 ]; then
  : "${MINIO_ACCESS_KEY:?}" "${MINIO_SECRET_KEY:?}" "${MINIO_ENDPOINT:?}" "${MINIO_BUCKET:?}"
fi

cache=/var/cache/quine-flatpak

# The architecture to build: the job's FLATPAK_ARCH, or the host's own.
# The aarch64 job runs on runner-arm64-linux-emulated (since 2026-12-19,
# off runner-arm64-linux, whose root disk these caches filled): x86 hosts
# that run aarch64 under QEMU (binfmt), so the container is asked for by
# platform. Each architecture has its own build cache; the SDK
# installation holds both.
arch=${FLATPAK_ARCH:-$(uname -m)}
case $arch in
  x86_64) platform=linux/amd64 ;;
  aarch64) platform=linux/arm64 ;;
  *)
    echo "unknown architecture: $arch" >&2
    exit 1
    ;;
esac
mkdir -p "$cache/sdk" "$cache/remmina-$arch"

exec podman run --rm --privileged --platform "$platform" \
  -v "$PWD":/src:ro \
  -v "$cache/sdk":/var/lib/flatpak \
  -v "$cache/remmina-$arch":/cache \
  -e UPLOAD="$UPLOAD" \
  -e COMMIT="${GITHUB_SHA:-unknown}" \
  -e RCLONE_CONFIG_STORE_TYPE=s3 \
  -e RCLONE_CONFIG_STORE_PROVIDER=Minio \
  -e RCLONE_CONFIG_STORE_ENDPOINT="${MINIO_ENDPOINT:-}" \
  -e RCLONE_CONFIG_STORE_ACCESS_KEY_ID="${MINIO_ACCESS_KEY:-}" \
  -e RCLONE_CONFIG_STORE_SECRET_ACCESS_KEY="${MINIO_SECRET_KEY:-}" \
  -e INCOMING="store:${MINIO_BUCKET:-}/flatpak/incoming" \
  quay.io/fedora/fedora:latest \
  bash /src/.forgejo/flatpak-build-in-container.sh
