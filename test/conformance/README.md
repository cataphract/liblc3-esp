# LC3 conformance tests

Runs the LC3 conformance test software published by the Bluetooth SIG on the fast encoder and decoder: 45 tests of the
encoder (ENC), the decoder (DEC) and both together (EDC), 7.5 and 10 ms frames, 8 to 48 kHz.

This is a development check. It is not a Bluetooth qualification, and this project has no connection with the
Bluetooth SIG and no endorsement from it.

## You need

* docker, and a network connection for the first run
* your own copy of the test software, the zip file "LC3 Conformance Interoperability Test Software" (tested with
  V1.0.10), from the page of the LC3 specification:
  <https://www.bluetooth.com/specifications/specs/low-complexity-communication-codec-1-0-1/>

The test software is not in this repository and the scripts do not download it. Its
[licence](https://btprodspecificationrefs.blob.core.windows.net/eula-lc3/Bluetooth-SIG-LC3-EULA.pdf) binds whoever
downloads or uses it, and does not allow giving it to others: read it first, and do not commit the zip file, anything
unpacked from it, or an image that contains it.

## Run

```
sh test/conformance/run.sh lc3_test_software.zip                 # all 45 tests
sh test/conformance/run.sh lc3_test_software.zip ENC EDC         # only names that contain ENC or EDC
sh test/conformance/run.sh -c -DLC3_ENCODER_LTPF=0 lc3_test_software.zip ENC
```

It prints a table with the largest difference from the SIG reference codec (`LC3.exe`) in each test, and exits with an error if a test fails
or does not complete. `-w` sets the work directory (default `~/.cache/liblc3-esp-conformance`: the unpacked software, the
test items, and the HTML reports and logs of every run under `runs/`), `-j` the number of tests in parallel.

The first run builds the docker image (GstPEAQ, wine, gcc, numpy), and the script of the test software then downloads
SoX and the EBU SQAM recordings, about 200 MB.

## How it works

* `docker/Dockerfile`: the tools. `run.sh`: starts the container with the tree and the zip file mounted read-only.
* `run_tests.py` builds `elc3` and `dlc3` from `liblc3/tools`, unpacks the zip file and runs its script, unmodified,
  once per test.
* The settings of each test come from its `.cfg` file in the package, with the commands of our codec and of PEAQ filled
  in. Five EDC files of V1.0.10 have the name and the mode (`decode`) of the decoder test inside; EDC tests
  always run here under their own name with encoder and decoder (`encdec`).
* PEAQ is GstPEAQ in its advanced version. The limit stays at the 0.06 ODG of the script; its readme allows 0.07 with
  GstPEAQ.
* The tests at 44.1 kHz are left out: `elc3` and `dlc3` do not take that rate.
* `peaq` sometimes hangs. `peaq_retry.sh` kills a run after two minutes and repeats it, up to three runs; the report says
  how often it happened.
* A test that does not complete (wine sometimes loses a process) is repeated once.
