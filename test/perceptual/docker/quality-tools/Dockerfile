# Everything test/perceptual/run.sh needs besides docker, in one image: ViSQOL v3 (Google, Apache-2.0) and the GstPEAQ
# "peaq" command (HSU-ANT, LGPL-2.1+), each at a pinned upstream commit, plus ffmpeg, gcc, python3, numpy and scipy.
#
#   docker build -t ghcr.io/cataphract/liblc3-esp-quality test/perceptual/docker/quality-tools
#   sh test/perceptual/run.sh          # runs the harness in the image; builds it first if it cannot be pulled
#
# The ViSQOL build compiles TensorFlow as a dependency: allow about an hour and 8 GB of RAM; the PEAQ build takes a
# minute. Bump the pins together with the Bazel version they need (ViSQOL's .bazelversion).
FROM ubuntu:22.04 AS visqol-build
ARG VISQOL_COMMIT=aeb3559fa982b9c40f4d6251c1086ba7ad34cd11
ARG BAZEL_VERSION=5.3.2
ARG BAZEL_SHA256=973e213b1e9207ccdd3ea4730c0f92cbef769ec112ac2b84980583220d8db845
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential ca-certificates curl git python3 python3-dev python3-numpy python3-pip unzip zip \
    && ln -s /usr/bin/python3 /usr/bin/python \
    && rm -rf /var/lib/apt/lists/*
RUN curl -fsSL -o /usr/local/bin/bazel \
        "https://github.com/bazelbuild/bazel/releases/download/${BAZEL_VERSION}/bazel-${BAZEL_VERSION}-linux-x86_64" \
    && echo "${BAZEL_SHA256}  /usr/local/bin/bazel" | sha256sum -c - \
    && chmod +x /usr/local/bin/bazel
WORKDIR /src
RUN git clone https://github.com/google/visqol.git . && git checkout "${VISQOL_COMMIT}"
# ViSQOL pins pffft (commit 7c3b5a7dc510 of bitbucket.org/jpommier/pffft), and that repository is gone (HTTP 410).
# Software Heritage archives the commit; the two files the BUILD rule uses are fetched by their git blob ids and
# checked against them, then Bazel is pointed at them in place of the Bitbucket repository.
RUN mkdir /pffft && cd /pffft \
    && for f in pffft.c:cf75b375286e99d009e93297c20c927cc94e45c5 pffft.h:5db3d113554227b3d807c6203f188656e77d2147; do \
         name=${f%%:*}; id=${f##*:}; \
         curl -fsSL -o "$name" "https://archive.softwareheritage.org/api/1/content/sha1_git:$id/raw/" \
         && [ "$(git hash-object "$name")" = "$id" ] || exit 1; \
       done \
    && printf 'cc_library(\n    name = "pffft_lib",\n    srcs = ["pffft.c"],\n    hdrs = ["pffft.h"],\n    visibility = ["//visibility:public"],\n)\n' > BUILD.bazel \
    && touch WORKSPACE
WORKDIR /src
RUN bazel build :visqol -c opt --override_repository=pffft_lib=/pffft && cp bazel-bin/visqol /visqol

FROM ubuntu:22.04 AS peaq-build
ARG GSTPEAQ_COMMIT=7397e49f5ede2f2429fb78f6663784e548401fec
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        autoconf automake build-essential ca-certificates git gtk-doc-tools libgstreamer1.0-dev \
        libgstreamer-plugins-base1.0-dev libtool pkg-config \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
RUN git clone https://github.com/HSU-ANT/gstpeaq.git . && git checkout "${GSTPEAQ_COMMIT}"
# The peaq tool prints the model output variables (the MOVs) only when its element's console_output is on; run_eval.py
# reads them from that output.
RUN sed -i 's/"console_output", FALSE/"console_output", TRUE/' src/peaq.c && grep -q '"console_output", TRUE' src/peaq.c \
    && touch ChangeLog && libtoolize && gtkdocize && aclocal -I m4 && autoheader && autoconf && automake --add-missing \
    && CFLAGS="-O2 -DGST_DISABLE_DEPRECATED" ./configure --prefix=/usr --disable-gtk-doc --disable-man \
    && make -j"$(nproc)" && make install DESTDIR=/out

FROM ubuntu:22.04
LABEL org.opencontainers.image.title="liblc3-esp-quality" \
      org.opencontainers.image.description="Runs test/perceptual of liblc3-esp: ViSQOL v3, GstPEAQ, ffmpeg, gcc, numpy and scipy" \
      org.opencontainers.image.source="https://github.com/google/visqol https://github.com/HSU-ANT/gstpeaq" \
      org.opencontainers.image.licenses="Apache-2.0 AND LGPL-2.1-or-later"
ENV DEBIAN_FRONTEND=noninteractive
# gcc builds test/perceptual/codec.c, ffmpeg (with soxr) cuts and expands the items, python3 with numpy and scipy runs
# run_eval.py and summarize.py, GStreamer is what peaq runs on
RUN apt-get update && apt-get install -y --no-install-recommends \
        ffmpeg gcc libc6-dev python3 python3-numpy python3-scipy \
        gstreamer1.0-plugins-base gstreamer1.0-plugins-good libgstreamer1.0-0 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=visqol-build /visqol /usr/local/bin/visqol
COPY --from=visqol-build /src/model /usr/local/share/visqol/model
COPY --from=visqol-build /src/LICENSE /usr/share/doc/visqol/LICENSE
COPY --from=peaq-build /out/usr/ /usr/
COPY --from=peaq-build /src/COPYING /usr/share/doc/gstpeaq/COPYING
RUN rm -f /usr/local/share/visqol/model/*.csv /usr/local/share/visqol/model/BUILD
ENV VISQOL_MODEL=/usr/local/share/visqol/model/libsvm_nu_svr_model.txt
# the plugin installs to /usr/lib/gstreamer-1.0, which Ubuntu's GStreamer does not search by itself
ENV GST_PLUGIN_PATH_1_0=/usr/lib/gstreamer-1.0
