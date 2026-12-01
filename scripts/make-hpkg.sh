#!/bin/bash
set -euo pipefail

# Build a Haiku .hpkg package (or stage its directory tree with --stage-only).
# Usage:
#   ./scripts/make-hpkg.sh [--stage-only]

STAGE_ONLY=0
for arg in "$@"; do
    case "$arg" in
        --stage-only)
            STAGE_ONLY=1
            ;;
        -h|--help)
            cat <<'EOF'
Usage: ./scripts/make-hpkg.sh [--stage-only]

Environment overrides:
  PKG_REV                  Package revision (default: 1)
  HPKG_ARCH                Target Haiku architecture (default: auto from uname -m)
  HPKG_PACKAGER            Packager "Name <email>" (default: git config or repo author)
  HPKG_VENDOR              Vendor string in .PackageInfo (default: "licensetest.ai")
  HPKG_LICENSE             License name in .PackageInfo & data/licenses/ (default: "wxfirstwork License")
  HPKG_WX_PKG              wxWidgets package requirement (default: auto wxqt_devel/wxgtk_devel, prefers wxqt_devel)
  HPKG_OUT                 Output .hpkg path (default: build/wxfirstwork-<ver>-<rev>-<arch>.hpkg)
  HPKG_SKIP_AUTO_WX_REQUIRES=1  Omit auto-detected lib:libwx_* entries from requires
  HPKG_EXTRA_REQUIRES      Additional newline- or space-separated requires entries
EOF
            exit 0
            ;;
        *)
            echo "error: unknown argument: $arg" >&2
            exit 2
            ;;
    esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$ROOT_DIR"

BINARY="${BINARY:-$ROOT_DIR/wxfirstwork}"
MANPAGE="$ROOT_DIR/wxfirstwork.1"
LICENSE_FILE="${LICENSE_FILE:-$ROOT_DIR/LICENSE}"
RDEF_FILE="$ROOT_DIR/haiku/wxfirstwork.rdef"

if [[ ! -x "$BINARY" ]]; then
    echo "error: binary not found at $BINARY (run 'make' first)" >&2
    exit 1
fi

if [[ ! -f "$LICENSE_FILE" ]]; then
    echo "error: license file not found at $LICENSE_FILE" >&2
    exit 1
fi

VERSION="$(sed -n 's/.*kVersion = "\([^"]*\)".*/\1/p' src/version.hpp | head -n1)"
if [[ -z "$VERSION" ]]; then
    echo "error: failed to parse kVersion from src/version.hpp" >&2
    exit 1
fi

PKG_REV="${PKG_REV:-1}"

if [[ -z "${HPKG_ARCH:-}" ]]; then
    UNAME_M="$(uname -m)"
    case "$UNAME_M" in
        x86_64|amd64) HPKG_ARCH="x86_64" ;;
        i?86|x86)     HPKG_ARCH="x86" ;;
        *)            HPKG_ARCH="$UNAME_M" ;;
    esac
fi

if [[ -z "${HPKG_PACKAGER:-}" ]]; then
    GIT_NAME="$(git config user.name 2>/dev/null || true)"
    GIT_EMAIL="$(git config user.email 2>/dev/null || true)"
    if [[ -n "$GIT_NAME" && -n "$GIT_EMAIL" ]]; then
        HPKG_PACKAGER="$GIT_NAME <$GIT_EMAIL>"
    else
        HPKG_PACKAGER="Larry Bruce Daniel <refgift@users.noreply.github.com>"
    fi
fi

HPKG_VENDOR="${HPKG_VENDOR:-licensetest.ai}"
HPKG_LICENSE="${HPKG_LICENSE:-wxfirstwork License}"
STAGE_DIR="$ROOT_DIR/build/hpkg"
HPKG_OUT="${HPKG_OUT:-$ROOT_DIR/build/wxfirstwork-${VERSION}-${PKG_REV}-${HPKG_ARCH}.hpkg}"

rm -rf "$STAGE_DIR"
mkdir -p \
    "$STAGE_DIR/apps" \
    "$STAGE_DIR/bin" \
    "$STAGE_DIR/data/deskbar/menu/Applications" \
    "$STAGE_DIR/data/licenses" \
    "$STAGE_DIR/documentation/man/man1" \
    "$STAGE_DIR/documentation/packages/wxfirstwork"

install -m 755 "$BINARY" "$STAGE_DIR/apps/wxfirstwork"

# Attach native Haiku application resources (signature, flags, version) when running on Haiku.
if [[ -f "$RDEF_FILE" ]] && command -v rc >/dev/null 2>&1 && command -v xres >/dev/null 2>&1; then
    RSRC_TMP="$ROOT_DIR/build/wxfirstwork.rsrc"
    rc -o "$RSRC_TMP" "$RDEF_FILE"
    xres -o "$STAGE_DIR/apps/wxfirstwork" "$RSRC_TMP"
    if command -v mimeset >/dev/null 2>&1; then
        mimeset -f "$STAGE_DIR/apps/wxfirstwork"
    fi
fi

# Relative symlinks work identically in /boot/system/packages and ~/config/packages.
ln -s "../apps/wxfirstwork" "$STAGE_DIR/bin/wxfirstwork"
ln -s "../../../../apps/wxfirstwork" "$STAGE_DIR/data/deskbar/menu/Applications/First Work"

install -m 644 "$LICENSE_FILE" "$STAGE_DIR/data/licenses/${HPKG_LICENSE}"
install -m 644 "$LICENSE_FILE" "$STAGE_DIR/documentation/packages/wxfirstwork/LICENSE"

if [[ -f "$MANPAGE" ]]; then
    install -m 644 "$MANPAGE" "$STAGE_DIR/documentation/man/man1/wxfirstwork.1"
fi
if [[ -f "$ROOT_DIR/README.md" ]]; then
    install -m 644 "$ROOT_DIR/README.md" "$STAGE_DIR/documentation/packages/wxfirstwork/README.md"
fi

# Auto-detect linked wxWidgets libraries from ELF DT_NEEDED entries (falling back to
# wx-config --libs if readelf is unavailable) and translate to Haiku `lib:` tokens
# (e.g., libwx_baseu-3.4.so.0 -> lib:libwx_baseu_3.4), plus wxqt_devel / wxgtk_devel.
WX_TOKENS=""
if command -v readelf >/dev/null 2>&1; then
    WX_TOKENS="$(readelf -d "$BINARY" 2>/dev/null \
        | sed -n 's/.*(NEEDED).*Shared library: \[\(libwx_[^]]*\)\].*/\1/p' \
        | sed 's/\.so.*//; s/-/_/g' \
        | sort -u || true)"
fi
if [[ -z "$WX_TOKENS" ]]; then
    WX_CFG="${WX_CONFIG:-wx-config}"
    if command -v "$WX_CFG" >/dev/null 2>&1; then
        WX_TOKENS="$("$WX_CFG" --libs core,base 2>/dev/null \
            | tr ' ' '\n' \
            | sed -n 's/^-l\(wx_.*\)/lib\1/p' \
            | sed 's/-/_/g' \
            | sort -u || true)"
    fi
fi

if [[ -z "${HPKG_WX_PKG:-}" ]]; then
    if grep -q 'libwx_qtu_' <<< "$WX_TOKENS"; then
        HPKG_WX_PKG="wxqt_devel"
    elif grep -q 'libwx_gtk' <<< "$WX_TOKENS"; then
        HPKG_WX_PKG="wxgtk_devel"
    else
        HPKG_WX_PKG="wxqt_devel"
    fi
fi

REQUIRES_LINES=$'\thaiku\n'
if [[ -n "$HPKG_WX_PKG" ]]; then
    REQUIRES_LINES+=$'\t'"${HPKG_WX_PKG}"$'\n'
    # On Haiku R1/beta6, wxqt_devel also requires libsdl_devel.
    if [[ "$HPKG_WX_PKG" == "wxqt_devel" ]]; then
        REQUIRES_LINES+=$'\t'"libsdl_devel"$'\n'
    fi
fi
if [[ "${HPKG_SKIP_AUTO_WX_REQUIRES:-0}" != "1" ]]; then
    while IFS= read -r lib_token; do
        [[ -z "$lib_token" ]] && continue
        REQUIRES_LINES+=$'\t'"lib:${lib_token}"$'\n'
    done <<< "$WX_TOKENS"
fi

if [[ -n "${HPKG_EXTRA_REQUIRES:-}" ]]; then
    for req in $HPKG_EXTRA_REQUIRES; do
        REQUIRES_LINES+=$'\t'"${req}"$'\n'
    done
fi

cat > "$STAGE_DIR/.PackageInfo" <<EOF
name			wxfirstwork
version			${VERSION}-${PKG_REV}
architecture	${HPKG_ARCH}
summary			"Golden Candlestick detector and IRON (71) endangerment mitigator"
description		"A modern C++23 + wxWidgets application that samples x86 RDRAND hardware entropy, applies mod-9 digital root reduction, detects the 2-6-8 Candlestick and 1-8-6 Endangerment sequences, and transmits IRON (71) with exact timing. Includes both the First Work GUI and --headless CLI mode."
packager		"${HPKG_PACKAGER}"
vendor			"${HPKG_VENDOR}"
licenses {
	"${HPKG_LICENSE}"
}
copyrights {
	"2013-2026 Larry Bruce Daniel, Atlanta, Georgia"
}
urls {
	"https://github.com/refgift/wxfirstwork"
}
provides {
	wxfirstwork = ${VERSION}
	app:wxfirstwork = ${VERSION}
	cmd:wxfirstwork = ${VERSION}
}
requires {
${REQUIRES_LINES%$'\n'}
}
EOF

if [[ "$STAGE_ONLY" -eq 1 ]]; then
    echo "Staged Haiku package tree in: $STAGE_DIR"
    exit 0
fi

if ! command -v package >/dev/null 2>&1; then
    cat >&2 <<EOF
error: Haiku 'package' command not found in PATH.
The package tree has been staged in:
  $STAGE_DIR

Run 'make hpkg' natively on Haiku OS to build:
  $HPKG_OUT
EOF
    exit 1
fi

mkdir -p "$(dirname "$HPKG_OUT")"
rm -f "$HPKG_OUT"
package create -C "$STAGE_DIR" "$HPKG_OUT"
echo "Created Haiku package: $HPKG_OUT"
