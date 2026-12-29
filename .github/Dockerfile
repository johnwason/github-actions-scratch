FROM debian:sid
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends default-jdk ca-certificates zlib1g-dev libssl-dev \
    libusb-1.0-0-dev libdbus-1-dev libbluetooth-dev git cmake g++ ninja-build swig libboost-all-dev python3 libgtest-dev \
    gdb libc6-dbg && apt-get clean
COPY abrt_gdb.c /abrt_gdb.c
RUN gcc -shared -fPIC -O2 -o /abrt_gdb.so /abrt_gdb.c
