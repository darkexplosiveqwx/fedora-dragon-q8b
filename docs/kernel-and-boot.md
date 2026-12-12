# Kernels, boot entries and `dnf upgrade`

The Dragon Q8B needs a kernel that carries the Q8B patch queue and the board
device tree. This page describes how that kernel is kept as the one the board
boots, how to try it without risk, and how the device tree gets from the
package to the kernel.

## The Q8B kernel

The `kernel` packages in the COPR are a rebuild of Fedora's own kernel: same
source, same `kernel.spec`, same configuration, plus the patch queue and a
small configuration fragment (`config/kernel-local`). Their release carries
the build id `q8b`, for example `7.3.8-300.q8b.102.1.fc45`.

`dragon-q8b-kernel` is a meta-package that requires exactly the kernel build
the other packages were published with. `dragon-q8b-support` requires it, so
the support bundle and the kernel always match.

## Trying the kernel once

Like any newly installed Fedora kernel, the Q8B kernel becomes the default
boot entry. The kernels that were installed before stay in the boot menu.

To try it without changing the default, run the bootstrap script with
`--trial-boot`:

```shell
sudo ./scripts/bootstrap-fedora-dragon-q8b.sh --copr gjpin/dragon-q8b --trial-boot
```

Only the next boot uses the Q8B kernel. If the board does not come up (keep a
serial console attached for the first boot), power-cycle it and it starts the
kernel that works today. When it does come up, make the Q8B kernel the
default with the `grubby --set-default` command the script prints.

## Stock Fedora kernels and `dnf upgrade`

Stock Fedora kernels stay installed as fallback boot entries, but they do not
ship the Q8B device tree. Three mechanisms keep a routine `dnf upgrade` from
moving the board onto one:

- The Q8B kernel's release carries the build id `q8b` (for example
  `7.3.8-300.q8b.98.1.fc45`), which rpm ranks above the stock kernel of the
  same version (`7.3.8-300.fc45`). dnf therefore takes the Q8B build and does
  not install the stock kernel of that version next to it. A stock kernel is
  still installed when Fedora releases a newer version before its Q8B rebuild
  is in COPR.
- `96-dragon-q8b.install` runs after Fedora has made a newly installed kernel
  the default. If that kernel has no Q8B device tree and the previous default
  was a Q8B kernel, the previous default is restored. A default that was
  already a stock kernel is left alone.
- `dragon-q8b-kernel` is listed in `/etc/dnf/protected.d`. dnf keeps three
  kernels and never removes the running one. If the board runs a stock kernel
  while newer kernels arrive, the Q8B kernel can fall out of that limit, and
  removing it would also remove `dragon-q8b-kernel` and `dragon-q8b-support`.
  With the protection dnf stops with an error naming the protected package
  instead. Boot the Q8B kernel and upgrade again, or skip kernels for that
  run with `sudo dnf upgrade --exclude='kernel*'`.

Kernels published before December 2026 used the build id `dragonq8b`, which
ranks below `fc`; they are replaced by the first `q8b` build.

## Removing the support bundle

Empty the protection file first, then remove the packages:

```shell
sudo truncate -s 0 /etc/dnf/protected.d/dragon-q8b-kernel.conf
sudo dnf remove dragon-q8b-support dragon-q8b-kernel
```

## How the device tree is loaded

The Q8B kernel boots with the board DTB from the patch queue, which
`dragon-q8b-boot` installs as `/boot/dtb-<version>/` and names in the
`devicetree` line of the kernel's boot entry. Enabled overlays
([hardware.md](hardware.md#device-tree-overlays)) are merged into that file.
Two details make this work on Radxa's UEFI with Fedora's GRUB:

- Fedora's GRUB stops reading a boot entry at its first blank line, and
  kernel-install ends entries with one, so the `devicetree` line goes right
  after the `initrd` line. Below the blank line GRUB ignores it and the kernel
  gets the firmware's built-in DT (`/chosen/radxa,dtb-builtin`).
- With UEFI Device Tree Loading and Device Tree Auto Fixup enabled (the
  defaults, and what Radxa's Fedora guide uses), the firmware rewrites the DTB
  GRUB installs with its Third-party OS Compatibility workarounds: it adds the
  `lenovo,thinkpad-x13s` compatible, shrinks the PCIe windows and deletes the
  QPS615 nodes the onboard Ethernet needs. It skips a DTB whose `/chosen`
  already has `radxa,dtb-fixup-applied`, so the installed Q8B DTB carries that
  marker.

Keep both UEFI settings enabled: stock fallback kernels have no `devicetree`
line and boot on the firmware's DT with its workarounds.

`scripts/validate-runtime.sh` checks that the running device tree is the
installed Q8B DTB, not the firmware's.

## Kernel command line

Board-owned kernel arguments (only `clk_ignore_unused` by default) are
appended to Fedora's existing command line: to every boot entry, to an
existing `/etc/kernel/cmdline`, and to `GRUB_CMDLINE_LINUX` in
`/etc/default/grub` so that `grub2-mkconfig` keeps them. The rest of the
command line is never replaced, and removing `dragon-q8b-boot` removes only
the arguments it added.

Add arguments of your own with `grubby --args` or by appending to
`/etc/kernel/cmdline`.

## Initramfs

`/etc/dracut.conf.d/40-dragon-q8b.conf` puts the remote processor, UFS and
SD/eMMC drivers and the firmware the board's device tree requests into every
initramfs, so they are available before the root filesystem is mounted. The
kernel packages build the initramfs when they are installed; see
[firmware-updates.md](firmware-updates.md#firmware-that-linux-loads) for
firmware updates that arrive without a kernel.

## Secure Boot

The COPR kernel is not signed. The bootstrap script stops when Secure Boot is
enabled; enroll a signing key of your own and sign the kernel, or keep Secure
Boot off.
