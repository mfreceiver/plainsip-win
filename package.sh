#!/bin/bash
set -eu
cd "$(dirname "$0")"
bash build.sh
g++ -std=c++17 tests/check.cpp -o build/check
build/check
(
 cd build/pjproject-2.16
 for file in third_party/{gsm/COPYRIGHT,resample/COPYING,speex/COPYING,srtp/LICENSE}; do
   echo "PJPROJECT 2.16 / $file"
   cat "$file"
   echo
 done
 echo "FFmpeg 7.1.2 / LGPL v2.1 or later"
 cat ../ffmpeg-7.1.2/COPYING.LGPLv2.1
) > NOTICES.txt
zip -q -j dist/PlainSIP-win-x64.zip dist/PlainSIP.exe LICENSE README.md THIRD_PARTY.md NOTICES.txt
zip -q dist/PlainSIP-source.zip .gitignore .clang-format LICENSE README.md THIRD_PARTY.md NOTICES.txt app.cpp recording.cpp app.rc app.manifest phone.{h,ico,svg} sip.h ui.h client.mk build.sh package.sh tests/{check.cpp,smoke.cpp,pbx.py} build/pj.tar.gz build/ffmpeg.tar.xz
(cd dist && sha256sum PlainSIP.exe PlainSIP-win-x64.zip PlainSIP-source.zip > SHA256SUMS)
