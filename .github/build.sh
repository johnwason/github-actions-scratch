#!/bin/bash
# In the armhf container: Core + Java with the flags of the CI job that crashed (asserts on, symbols kept)
set -e; cd /build
F="-g -O2 -fstack-protector-strong -fstack-clash-protection -Wformat -Werror=format-security -D_LARGEFILE_SOURCE -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64 -Wdate-time -D_FORTIFY_SOURCE=2"
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS_RELEASE= -DCMAKE_CXX_FLAGS_RELEASE= \
  -DCMAKE_C_FLAGS="$F" -DCMAKE_CXX_FLAGS="$F" -DBUILD_GEN=ON -DBUILD_TESTING=ON -DBUILD_JAVA=ON \
  -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON -DBoost_USE_STATIC_LIBS=OFF /src
cmake --build . -j4 --target RobotRaconteurJavaTest
test -f /build/test/out/scripts/test_java_loopback || ls -R /build/test/out | head -50
