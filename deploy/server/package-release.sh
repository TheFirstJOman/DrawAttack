#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SERVER_BIN="${1:-${ROOT_DIR}/build/DrawAttack-server}"
OUTPUT_DIR="${2:-${ROOT_DIR}/dist}"
ARCHIVE_NAME="DrawAttack-Server-linux-x86_64.tar.gz"

if [[ ! -x "${SERVER_BIN}" ]]; then
  echo "Server binary not found or not executable: ${SERVER_BIN}" >&2
  echo "Usage: $0 /path/to/DrawAttack-server [output-directory]" >&2
  exit 1
fi

STAGING_DIR="$(mktemp -d)"
trap 'rm -rf "${STAGING_DIR}"' EXIT
PACKAGE_DIR="${STAGING_DIR}/DrawAttack-Server"
mkdir -p "${PACKAGE_DIR}"

install -m 0755 "${SERVER_BIN}" "${PACKAGE_DIR}/DrawAttack-server"
install -m 0644 "${ROOT_DIR}/res/server.xml" "${PACKAGE_DIR}/server.xml"
install -m 0644 "${ROOT_DIR}/res/words.txt" "${PACKAGE_DIR}/words.txt"
install -m 0644 "${ROOT_DIR}/LICENSE" "${PACKAGE_DIR}/LICENSE"
install -m 0644 "${ROOT_DIR}/deploy/server/drawattack.service" "${PACKAGE_DIR}/drawattack.service"
install -m 0644 "${ROOT_DIR}/deploy/server/README.md" "${PACKAGE_DIR}/README.md"

mkdir -p "${OUTPUT_DIR}"
tar -C "${STAGING_DIR}" -czf "${OUTPUT_DIR}/${ARCHIVE_NAME}" DrawAttack-Server
printf 'Created %s\n' "${OUTPUT_DIR}/${ARCHIVE_NAME}"
