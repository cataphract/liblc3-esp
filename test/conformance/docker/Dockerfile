# What test/conformance/run.sh needs besides docker: the "peaq" command of GstPEAQ (HSU-ANT, LGPL-2.1+) at a pinned
# commit, wine for the Windows programs of the test software, gcc, python3 and numpy. It contains nothing of the test
# software itself: run.sh mounts the copy of the user. Built by run.sh:
#
#   docker build -t liblc3-esp-conformance test/conformance/docker
FROM ubuntu:22.04 AS peaq-build
ARG GSTPEAQ_COMMIT=7397e49f5ede2f2429fb78f6663784e548401fec
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        autoconf automake build-essential ca-certificates git gtk-doc-tools libgstreamer1.0-dev \
        libgstreamer-plugins-base1.0-dev libtool pkg-config \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
RUN git clone https://github.com/HSU-ANT/gstpeaq.git . && git checkout "${GSTPEAQ_COMMIT}"
RUN touch ChangeLog && libtoolize && gtkdocize && aclocal -I m4 && autoheader && autoconf && automake --add-missing \
    && CFLAGS="-O2 -DGST_DISABLE_DEPRECATED" ./configure --prefix=/usr --disable-gtk-doc --disable-man \
    && make -j"$(nproc)" && make install DESTDIR=/out

FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive
RUN dpkg --add-architecture i386 && apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl gcc libc6-dev python3 python3-numpy wine wine32 wine64 \
        gstreamer1.0-plugins-base gstreamer1.0-plugins-good libgstreamer1.0-0 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=peaq-build /out/usr/ /usr/
COPY --from=peaq-build /src/COPYING /usr/share/doc/gstpeaq/COPYING
# the plugin installs to /usr/lib/gstreamer-1.0, which Ubuntu's GStreamer does not search by itself
ENV GST_PLUGIN_PATH_1_0=/usr/lib/gstreamer-1.0 WINEDEBUG=-all WINEDLLOVERRIDES=mscoree,mshtml=
