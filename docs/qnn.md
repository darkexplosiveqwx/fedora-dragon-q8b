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
sudo dragon-q8b-qnn verify                      # files, FastRPC and QNN platform validation
dragon-q8b-qnn status                           # configured and installed versions
```

The SDK is installed under `/opt/qualcomm/qairt`, with `current` pointing at
the installed version. To install from an archive you downloaded yourself,
pass `--archive FILE`; it must be the official archive with the pinned
checksum.

## Running SDK programs

The SDK's shared libraries are not put on the system-wide library path, where
they could shadow system libraries for every program. Run SDK programs
through the helper, which sets the library and DSP search paths for that
program only, or set `LD_LIBRARY_PATH` yourself for your own applications:

```shell
dragon-q8b-qnn exec qnn-net-run --backend libQnnHtp.so ...
```

Login shells get `QNN_SDK_ROOT`, `QAIRT_SDK_ROOT`, `QNN_TARGET` and
`QNN_DSP_ARCH`, the SDK's `bin` directory on `PATH`, and the QNN skel
directory on the FastRPC search path, from `/etc/profile.d/dragon-q8b-qnn.sh`.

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
