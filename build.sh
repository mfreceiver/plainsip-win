#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p build dist
export PATH="$PWD/build/tc/usr/bin:$PATH"
target=x86_64-w64-mingw32
if [ -d build/tc ]; then
 for tool in gcc g++; do ln -sf "$target-$tool-posix" "build/tc/usr/bin/$target-$tool"; done
fi
cd build
if [ ! -d pjproject-2.16 ]; then
 [ -f pj.tar.gz ] || curl -fLsS https://codeload.github.com/pjsip/pjproject/tar.gz/refs/tags/2.16 -o pj.tar.gz
 echo '3af2e481d51aaa095897820fa2ee26c30e530590c6ca56d23e4133bbdad369eb  pj.tar.gz' | sha256sum -c -
 tar xf pj.tar.gz
fi
cd pjproject-2.16
if [ ! -f .ready ]; then
 echo '#define PJMEDIA_HAS_VIDEO 0' > pjlib/include/pj/config_site.h
 ./configure --host=$target --disable-video --disable-ssl --disable-libwebrtc --disable-opus --disable-ffmpeg --disable-sdl --disable-openh264 --disable-libyuv --disable-v4l2 --disable-libwebrtc-aec3
 echo "export CFLAGS += -Wno-error=incompatible-pointer-types -Wno-error=int-conversion" > user.mak
 make dep
 make -j8 lib
 touch .ready
fi
cd ../..
make -f client.mk "$@"
