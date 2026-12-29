# A node of test_address_change.py: the demos built with the Avahi backend and an Avahi daemon of their own.
#
# libnss-mdns is left out on purpose: a connection must not depend on the system resolver knowing ".local" names.
FROM debian:trixie-slim

RUN apt-get update \
  && apt-get install -y --no-install-recommends \
    avahi-daemon \
    avahi-utils \
    cmake \
    dbus \
    gcc \
    iproute2 \
    libavahi-client-dev \
    libc6-dev \
    libssl-dev \
    libwebsockets-dev \
    ninja-build \
    pkg-config \
  && rm -rf /var/lib/apt/lists/*

COPY . /openeebus

RUN cmake -S /openeebus -B /build -G Ninja -DOPTION_MDNS_USE_AVAHI_CLIENT=ON \
  && cmake --build /build --parallel 4 --target heat_pump hems

CMD ["sh", "-c", "mkdir -p /run/dbus && dbus-daemon --system --fork && exec avahi-daemon --no-rlimits"]
