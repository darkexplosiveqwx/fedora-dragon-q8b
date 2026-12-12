# QAIRT / QNN (NPU)

`dragon-q8b-qnn` installs and maintains Qualcomm's AI Runtime (QAIRT, which
contains QNN, SNPE and Genie) for the board's NPU, the SC8280XP HTP v68
backend. `dragon-q8b-support` recommends the package, so a plain
`dnf install dragon-q8b-support` brings it along; the bootstrap script leaves
it out (`sudo dnf install dragon-q8b-qnn` adds it).

The RPM contains only the installer and the Fedora integration. Qualcomm's
licence prohibits standalone redistribution of the SDK, so it is downloaded
from Qualcomm Software Center onto your board after you accept the licence.

## Install the SDK

```shell
dragon-q8b-qnn license                          # where the SDK comes from, what you accept
sudo dragon-q8b-qnn install --accept-license    # download, verify the pinned SHA-256, install
sudo usermod -aG fastrpc "$USER"                # NPU access; log in again afterwards
dragon-q8b-qnn verify                           # NPU access and QNN platform validation
dragon-q8b-qnn status                           # configured and installed versions
```

The NPU's FastRPC device, `/dev/fastrpc-cdsp`, belongs to the `fastrpc`
group, so programs that use the NPU must run as a member of that group (or as
root). Without access QNN does not report a permission error; it reports an
unknown SoC. `verify` checks access first and says what to do.

The SDK is installed under `/opt/qualcomm/qairt`, with `current` pointing at
the installed version. To install from an archive you downloaded yourself,
pass `--archive FILE`; it must be the official archive with the pinned
checksum.

## Running SDK programs

Run every program that uses QNN, the SDK's tools and your own applications,
through the helper:

```shell
dragon-q8b-qnn exec qnn-net-run --backend libQnnHtp.so ...
```

For that one program it sets:

- the SDK's library directory on `LD_LIBRARY_PATH`. The SDK's shared
  libraries are not on the system-wide library path, where they could shadow
  system libraries for every program.
- the SDK's Python modules on `PYTHONPATH`, for its Python tools.
- the QNN skel directory on the FastRPC search path.
- `libcdsprpc.so`: QNN's HTP stub links against this unversioned name, which
  Fedora ships only in `fastrpc-devel`. The package has a private link to
  `libcdsprpc.so.1`.
- the SoC and VTCM settings described below.

### The SoC QNN is shown

The Linux builds of QNN do not know the SC8280XP's soc_id (449), and their
HTP backend refuses to start on it. Programs run through `exec` are shown
soc_id 460 instead, the SA8295P, which is the same silicon, so QNN uses all
four HVX threads of the NPU. QNN would prepare SA8295P graphs for 8 MB of
VTCM, but this CDSP has 4 MB, so every HTP graph that does not set a VTCM
size itself gets 4 MB. Programs started without `exec` see the real soc_id.

What this means for your programs:

- Graphs may ask for at most 4 MB of VTCM.
- QNN reports two HTP devices; use the default, device 0.
- Prepare context binaries on the board, or for the SA8295P (SoC model 39)
  with at most 4 MB of VTCM.
- Programs must load `libQnnHtp.so` with `dlopen()`, as QNN's documentation
  describes, to get the 4 MB default. Programs linked against it at build
  time must set the VTCM size of their graphs themselves.

If a QAIRT update ever prevents the 4 MB default, programs fall back to
soc_id 497, the QCS6490, with 2 MB and two HVX threads, and
`dragon-q8b-qnn verify` warns about it. [qnn-soc-id.md](qnn-soc-id.md)
explains the choice, with the measurements and trade-offs. The values are
set in `/etc/dragon-q8b/qnn.conf`. `DRAGON_Q8B_QNN_DEBUG=1` makes `exec` report
on stderr what it changed.

### Converting models on the board

The SDK's converter and quantizer are Python programs that need Python 3.12
and versions of NumPy and ONNX older than Fedora's:

```shell
sudo dnf install python3.12
python3.12 -m venv ~/.local/share/qairt-venv
~/.local/share/qairt-venv/bin/pip install numpy==1.26.4 onnx==1.17.0 pyyaml packaging setuptools
source ~/.local/share/qairt-venv/bin/activate
dragon-q8b-qnn exec qairt-converter --input_network model.onnx --output_path model.dlc
dragon-q8b-qnn exec qairt-quantizer --input_dlc model.dlc --output_dlc model.q8.dlc --input_list calibration.txt
```

Run them through `exec` as well: `qairt-quantizer` reads the soc_id too and
exits without a message on 449. The NPU of the SC8280XP (v68) runs 8-bit
quantized models.

### Performance profiles

`qnn-net-run --perf_profile burst` only takes effect when `--config_file`
loads the HTP backend extension; otherwise the NPU stays at its default
clocks, about 20% slower. A minimal configuration:

```json
{"backend_extensions": {"shared_library_path": "libQnnHtpNetRunExtensions.so",
                        "config_file_path": "htp.json"}}
```

where `htp.json` holds the backend's graph and device settings, or just `{}`.

Login shells get `QNN_SDK_ROOT`, `QAIRT_SDK_ROOT`, `QNN_TARGET` and
`QNN_DSP_ARCH`, the SDK's `bin` directory on `PATH`, and the QNN skel
directory on the FastRPC search path, from `/etc/profile.d/dragon-q8b-qnn.sh`.
They do not get the library path or the SoC and VTCM settings, so QNN
programs started directly from a login shell cannot use the HTP backend.

## Updates

The packaged pin follows the Qualcomm Software Center catalogue. Radxa's
documentation and Yocto recipes may name an older version.

After the first `--accept-license`, an update of the `dragon-q8b-qnn` package
installs the new SDK in the background, without asking again, as long as the
licence PDF in the new archive is unchanged. If the licence changed, run
`install --accept-license` again after reading it. When the new SDK cannot be
downloaded, the background refresh retries with a growing delay, up to twice
a day.

To pin a different official Community Edition archive on one machine, set
the `QAIRT_*` values in `/etc/dragon-q8b/qnn.conf`. The packaged pins are in
`/usr/lib/dragon-q8b/qnn.conf` and are replaced on every package update.

## Licensing

QAIRT Community Edition is the original Qualcomm distribution. Its AI Stack
licence permits application-incorporated object code but prohibits standalone
SDK redistribution. Consequently the COPR ships only the MIT-licensed
`dragon-q8b-qnn` integration, and neither this repository nor the COPR
contains the SDK.

## References

- [Radxa QAIRT installation](https://docs.radxa.com/en/dragon/q8b/app-dev/npu-dev/qairt-install)
- [Radxa FastRPC setup](https://docs.radxa.com/en/dragon/q8b/app-dev/npu-dev/fastrpc-setup)
- [Qualcomm AI Engine Direct SDK](https://www.qualcomm.com/developer/software/qualcomm-ai-engine-direct-sdk)
