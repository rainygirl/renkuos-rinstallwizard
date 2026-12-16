#!/bin/sh
# Builds tests/safety_test.cpp with the host compiler against the host's
# OpenSSL (3 or later: Ed25519) and runs it, also against files downloaded
# from one live repository of pkgman.rainygirl.com (default x86_gcc2); then
# runs the system check's decisions (tests/preflight_test.cpp) and checks
# that every string the app shows has its translations.
#
#   tests/run-host-tests.sh [arm64|x86_64|x86_gcc2]
#
# OPENSSL_PREFIX points at the OpenSSL to use when pkg-config does not know
# it (Homebrew's openssl@3 is found by itself).
set -e
REPO="${1:-x86_gcc2}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
BASE="https://pkgman.rainygirl.com/$REPO"
W="$(mktemp -d "${TMPDIR:-/tmp}/riw-test.XXXXXX")"
trap 'rm -rf "$W"' EXIT

if [ -z "$OPENSSL_PREFIX" ] && command -v brew > /dev/null 2>&1; then
	OPENSSL_PREFIX="$(brew --prefix openssl@3 2> /dev/null || true)"
fi
if [ -n "$OPENSSL_PREFIX" ]; then
	SSL_FLAGS="-I$OPENSSL_PREFIX/include -L$OPENSSL_PREFIX/lib -lcrypto"
else
	SSL_FLAGS="$(pkg-config --cflags --libs libcrypto)"
fi

# -iquote, not -I: on a case-insensitive disk src/Strings.h would stand in
# for <strings.h>.
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -iquote "$HERE/src" \
	-o "$W/safety_test" "$HERE/tests/safety_test.cpp" "$HERE/src/Safety.cpp" \
	"$HERE/src/Crypto.cpp" $SSL_FLAGS

mkdir "$W/files"
curl -fsS -o "$W/files/SHA256SUMS" "$BASE/SHA256SUMS"
curl -fsS -o "$W/files/SHA256SUMS.sig" "$BASE/SHA256SUMS.sig"
# The smallest package the list names.
PKG=$(grep ' packages/' "$W/files/SHA256SUMS" | awk '{print $2}' | sort -u | while read -r p; do
	printf '%s %s\n' "$(curl -fsSI "$BASE/$p" | tr -d '\r' \
		| awk 'tolower($1) == "content-length:" {print $2}')" "$p"
done | sort -n | head -1 | cut -d' ' -f2)
curl -fsS -o "$W/files/package.hpkg" "$BASE/$PKG"
echo "$PKG" > "$W/files/package-path"
echo "repository $BASE, package $PKG"

"$W/safety_test" "$HERE/tests/fixtures" "$W/files"

c++ -std=c++17 -Wall -Wextra -iquote "$HERE/src" -o "$W/wrap_test" \
	"$HERE/tests/wrap_test.cpp"
"$W/wrap_test"
c++ -std=c++17 -Wall -Wextra -iquote "$HERE/src" -o "$W/preflight_test" \
	"$HERE/tests/preflight_test.cpp" "$HERE/src/Preflight.cpp"
"$W/preflight_test"
python3 -I "$HERE/tests/check-strings.py"
