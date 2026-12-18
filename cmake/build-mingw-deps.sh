#!/bin/sh
# Pinned upstream releases. Install only target headers and libraries.
set -eu
work=$(mktemp -d)
cd "$work"
target=x86_64-w64-mingw32
prefix=/opt/mingw
fetch() {
    if [ -f "/tmp/deps/${1##*/}" ]; then
        cp "/tmp/deps/${1##*/}" dep.tar.gz
    else
        curl -fLsS --retry 3 "$1" -o dep.tar.gz
    fi
    echo "$2  dep.tar.gz" | sha256sum -c -
    tar xzf dep.tar.gz
}
fetch https://github.com/openssl/openssl/releases/download/openssl-3.5.10/openssl-3.5.10.tar.gz \
    809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
(
    cd openssl-3.5.10
    ./Configure mingw64 --cross-compile-prefix=$target- --prefix=$prefix --libdir=lib \
        no-shared no-tests no-apps no-module no-autoload-config
    make -s -j8 build_libs
    make -s install_dev
)
fetch https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.50/pcre2-10.50.tar.gz \
    6b82c13aec938cc8187e31d067277160ebd2262524c3ecd2dbf392511d623e4d
(
    cd pcre2-10.50
    ./configure --host=$target --prefix=$prefix --disable-shared --disable-pcre2grep-libz \
        --disable-pcre2grep-libbz2 --disable-pcre2test-libreadline
    make -s -j8 libpcre2-8.la
    install -m 644 src/pcre2.h "$prefix/include/"
    install -m 644 .libs/libpcre2-8.a "$prefix/lib/"
)
fetch https://github.com/jedisct1/libsodium/releases/download/1.0.22-RELEASE/libsodium-1.0.22.tar.gz \
    adbdd8f16149e81ac6078a03aca6fc03b592b89ef7b5ed83841c086191be3349
(
    cd libsodium-1.0.22
    ./configure --host=$target --prefix=$prefix --disable-shared
    make -s -j8 install
)
cd /
rm -rf "$work"
