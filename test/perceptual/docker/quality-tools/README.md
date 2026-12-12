# Quality image

The image `test/perceptual/run.sh` runs the harness in, so that docker is the only requirement on the host:

* ViSQOL v3 (google/visqol, Apache-2.0), built with Bazel 5.3.2 at a pinned commit; the build compiles TensorFlow and
  takes about an hour. `visqol` and its models are kept (`$VISQOL_MODEL` is the audio-mode model).
* GstPEAQ (HSU-ANT/gstpeaq, LGPL-2.1-or-later) at a pinned commit: the `peaq` command, basic version, patched to print
  the model output variables (MOVs) that `run_eval.py` reads.
* gcc, ffmpeg with soxr, python3 with numpy and scipy.

```
docker build -t ghcr.io/cataphract/liblc3-esp-quality test/perceptual/docker/quality-tools
sh test/perceptual/run.sh        # pulls the image, builds it here when it cannot be pulled
```

The tools by hand (48 kHz WAV input):

```
docker run --rm -v "$PWD:/data" IMAGE peaq /data/ref.wav /data/deg.wav
docker run --rm -v "$PWD:/data" IMAGE visqol --reference_file /data/ref.wav --degraded_file /data/deg.wav \
    --similarity_to_quality_model /usr/local/share/visqol/model/libsvm_nu_svr_model.txt
```

ViSQOL's pffft dependency lives in a Bitbucket repository that no longer exists; the Dockerfile fetches the two files
of the pinned commit from Software Heritage and checks their git hashes.
