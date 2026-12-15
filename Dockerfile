FROM ubuntu:24.04
RUN apt-get update -qq \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends ddcutil >/dev/null \
 && rm -rf /var/lib/apt/lists/*
