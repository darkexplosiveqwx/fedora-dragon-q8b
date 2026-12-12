# Firmware updates

The Dragon Q8B has two kinds of firmware, and they are updated in different
ways:

| | Firmware that Linux loads | Boot firmware in the SPI NOR |
| --- | --- | --- |
| What | ADSP, CDSP and QUPv3 images, Hexagon DSP libraries | Radxa's EDK II (UEFI) with Qualcomm's boot chain: XBL, TrustZone, hypervisor, AOP |
| Package | `dragon-q8b-firmware`, plus Fedora's `qcom-firmware` | `dragon-q8b-edk2` (optional) |
| Lives in | `/usr/lib/firmware`, `/usr/share/qcom`, and a copy in the initramfs | The SPI NOR flash on the board |
| Updated by | `dnf upgrade` | Only by you, with `dragon-q8b-edk2-update update_spinor` |
| Takes effect | After the next boot | After the next boot |

Neither `dnf upgrade` nor the bootstrap script ever writes to the SPI NOR.

## Firmware that Linux loads

`dragon-q8b-firmware` ships the files Fedora's `qcom-firmware` does not have
for this board: Radxa's ADSP image (which also runs the fan control), the
CDSP image, the QUPv3 firmware and the Hexagon DSP libraries that FastRPC
serves to the DSPs. Everything else (GPU, video, Wi-Fi and Bluetooth
firmware) comes from Fedora's own firmware packages.

A normal upgrade brings new versions:

```shell
sudo dnf upgrade
```

The remote processors start from the initramfs, which holds its own copy of
these files. The initramfs is built when a kernel is installed, and a
firmware package does not rebuild it. When `dragon-q8b-firmware` or
`qcom-firmware` was updated without a new kernel in the same transaction,
rebuild the initramfs of the running kernel before you reboot:

```shell
sudo dracut --force
sudo reboot
```

To see which image a remote processor runs and whether it is up:

```shell
grep -H . /sys/class/remoteproc/remoteproc*/{firmware,state}
```

## SPI NOR / EDK2 firmware updates

The `dragon-q8b-edk2` package ships Radxa's prebuilt EDK II images for
SC8280XP in `/usr/lib/edk2/radxa/sc8280xp` (also reachable through the
`radxa-dragon-q8b` symlink) and the `dragon-q8b-edk2-update` command, which
writes them to the board's SPI NOR from the running system. No firmware file
has to be downloaded, and no USB cable or EDL mode is needed for a routine
update.

Installing or upgrading the package never writes firmware. That only happens
when you run `update_spinor` or `restore_spinor`.

### Install the updater

`dragon-q8b-support` recommends `dragon-q8b-edk2`, so a plain
`dnf install dragon-q8b-support` brings it along. The bootstrap script
installs without weak dependencies and leaves it out. Install it by itself
with:

```shell
sudo dnf install dragon-q8b-edk2    # also installs edl-ng and the .NET runtime
```

The package can be removed again at any time.

The updater needs the Q8B kernel to be running: the NOR belongs to TrustZone
and is reached through the `qcom_scm_storage` MTD device, which that kernel
provides (`CONFIG_MTD_QCOM_SCM_STORAGE`). The device is found by that name,
not by a fixed `/dev/mtdN`, so there is no device name to pass.

### Check what is installed

```shell
sudo dragon-q8b-edk2-update status
```

`status` only reads. It prints when the packaged firmware and the one in the
NOR were built, lists the images that differ, and exits with:

| Exit status | Meaning |
| --- | --- |
| 0 | The NOR holds the packaged firmware. Nothing to do. |
| 2 | At least one image differs. `update_spinor` would write the packaged firmware. |
| 3 | Images differ and the NOR holds a newer firmware than the package. `update_spinor` refuses without `--allow-downgrade`. |
| 1 | Error, for example no `qcom_scm_storage` device because a stock kernel is running. |

A board can be ahead of the package. The images come from Radxa's
[`edk2-qualcomm`](https://github.com/radxa-pkg/edk2-qualcomm) package, which
can be behind the builds on
[Radxa's download page](https://docs.radxa.com/en/dragon/q8b/download). The
build time in the XBL image decides which one is newer.

### Update

```shell
sudo dragon-q8b-edk2-update update_spinor
sudo reboot
```

`update_spinor` uses the routine from Armbian's `radxa-edk2-spinor` extension
unchanged. It

- only runs on a Radxa Dragon Q8B. Other Qualcomm boards can have a
  `qcom_scm_storage` device too, and these images would leave them unbootable;
- does not replace a newer firmware. `update_spinor --allow-downgrade` writes
  the older one anyway;
- saves the current NOR to `/var/backups/spinor-<timestamp>.bin` first (32 MiB
  per update, readable by root only);
- writes the boot chain images with `edl-ng` from a scratch copy and reads
  each one back. Partitions without an image, among them the UEFI variable
  store and the board's provisioning data, are not touched, so UEFI settings
  and boot entries survive;
- ignores a lost terminal, Ctrl-C and `SIGTERM` while it writes, so a dropped
  SSH session cannot stop it half way, and appends its output to
  `/var/log/dragon-q8b-edk2-update.log`.

Writing takes about a minute. The new firmware is used from the next boot.
After the reboot, `status` should exit with 0.

Copy the backup the update made, or a copy of
`/usr/lib/edk2/radxa/sc8280xp`, to another machine before you reboot. A board
that does not come up again cannot hand it to you.

### If the update fails

**Do not reboot or power off.** The board keeps running the firmware it
booted with and stays usable until then.

1. Run `sudo dragon-q8b-edk2-update update_spinor` again. It starts over.
2. `sudo dragon-q8b-edk2-update status` lists the images that still differ.
3. If it keeps failing, put the backup back (next section).

### Go back to the previous firmware

```shell
sudo dragon-q8b-edk2-update restore_spinor /var/backups/spinor-<timestamp>.bin
```

`restore_spinor` undoes an update from the running system, both when an
update keeps failing and when the new firmware boots but misbehaves. It takes
only a full dump of this NOR with the same partition layout, writes every
partition an update writes (and both partition tables) back from it with the
same protection against a lost terminal, and reads them back.

TrustZone refuses writes to the partitions it keeps for itself. Those, the
UEFI variables among them, stay as they are, so a dump cannot be written back
in one piece from the running system.

If a restore fails, the same rule applies: do not reboot, and run it again.
If it keeps failing, `update_spinor` (with `--allow-downgrade` if it asks for
it) writes the complete packaged firmware and checks it, which leaves a
consistent set of images.

To make a backup at any other time:

```shell
sudo dragon-q8b-edk2-update backup_spinor /root/spinor-my-backup.bin
```

Without a file name the dump goes to `/var/backups/spinor-<timestamp>.bin`.

### A board that no longer boots

It cannot be repaired from its own system. It has to be flashed from another
computer in EDL mode with the `prog_firehose_*.elf` programmer from the same
firmware directory, as described in
[Radxa's SPI firmware guide](https://docs.radxa.com/en/dragon/q8b/low-level-dev/spi-fw).
That is what the off-board copy of a backup or of the firmware directory is
for.

### How a new firmware release reaches you

1. Radxa tags a release in `radxa-pkg/edk2-qualcomm`.
2. The nightly refresh of this repository picks the tag up and opens a pull
   request with the new pin ([maintenance.md](maintenance.md)).
3. A maintainer merges it, and the build publishes a new `dragon-q8b-edk2` to
   COPR.
4. `sudo dnf upgrade` installs the new images on your board. Nothing is
   written to the NOR.
5. `sudo dragon-q8b-edk2-update status` now exits with 2. Run `update_spinor`
   when it suits you and reboot.

Where the images, the write routine and `edl-ng` come from is described in
[radxa-os-porting.md](radxa-os-porting.md) and
[`vendor/README.md`](../vendor/README.md).
