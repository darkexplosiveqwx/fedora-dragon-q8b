# Fresh start: build and publish the packages yourself

This guide takes a new checkout from source files to tested Fedora packages for
the Radxa Dragon Q8B, in a COPR project of your own. To install the packages
that are already published, see the [README](../README.md#install) instead.

The repository builds a Fedora kernel with the Q8B patch queue, then packages
the board-specific firmware, boot integration, device-tree overlays, ALSA UCM
configuration, the firmware updater, and dependency meta-packages.

## 1. Clone and prepare the sources

Clone the repository and materialize the large source archives tracked by Git
LFS:

```shell
git clone https://github.com/gjpin/fedora-dragon-q8b.git
cd fedora-dragon-q8b
git lfs install
git lfs pull
```

The vendored inputs are pinned and checksummed. Validate them before building:

```shell
./scripts/validate-vendor.sh
```

## 2. Build the source RPMs

The build must run in Fedora or a Fedora container/VM. Native macOS does not
provide the Fedora RPM and kernel packaging tools required by this project.

Install the build dependencies in Fedora:

```shell
sudo dnf install \
  fedpkg fedora-packager rpm-build rpmdevtools kernel-rpm-macros \
  python3-devel make gcc flex bison openssl dtc ShellCheck
```

The quick checks that CI runs first (ShellCheck, vendored inputs, specs, the
helper scripts' tests, and a source and binary build of every support package)
are in `scripts/ci-checks.sh`. Run it directly on Fedora, or on any host with
Docker or Podman through `scripts/ci-smoke.sh`.

Prepare the build directories and Fedora kernel source:

```shell
mkdir -p build/kernel build/srpms
./scripts/prepare-kernel-source.sh \
  --release 45 \
  --output build/kernel
```

Check the downstream patch queue against Fedora's prepared kernel source:

```shell
./scripts/check-patch-redundancy.sh \
  --kernel-dir build/kernel/kernel \
  --patch-dir build/kernel/dragon-q8b-patches \
  --patch-list config/armbian-sc8280xp-edge-patches.list \
  --output build/kernel/patch-status.tsv
```

Build and validate the SRPMs. Packaging or spec changes are not complete until
this sequence succeeds; CI runs the same gate, and COPR only publishes after
it:

```shell
./scripts/build-srpms.sh \
  --release 45 \
  --source-dir build/kernel/kernel \
  --output build/srpms
./scripts/validate-srpms.sh build/srpms
```

The output contains eleven SRPMs: the Fedora `kernel` rebuild, eight board
components, and two dependency meta-packages.

The kernel build starts from Fedora's `kernel.spec`; it is not a Debian
kernel repackaging. A local build takes its release from the current commit:
the kernel build id is `q8b.<commit time>.<commit id>` and the support RPMs
get the release `1.<commit time>.<commit id>`. CI uses `q8b.<run>.<attempt>`
for the kernel and a matching unique release for every support RPM, so
repeated builds cannot reuse an older COPR NVR.

### The patch redundancy report

The redundancy report tests each patch against the post-Fedora-patch source.
`FEDORA_PRESENT_EXACT` means Fedora already contains that exact change;
`REQUIRED` means the exact change is not present and still applies;
`COVERED_BY_Q8B_QUEUE` means an earlier Q8B patch already provides it; and
`REVIEW_REQUIRED` stops the build for manual semantic review. `REQUIRED` is a
repeatable patch-level result, not a guarantee that no semantically equivalent
code exists, so semantic reworks should be reviewed before promotion.

Patches of this repository itself live in `config/kernel-patches/`. They are
applied after the Armbian queue and classified by the same step (reported as
`local/NAME`).

### Checking the kernel inputs without a full build

This is the gate the refresh workflow uses. `--compile` needs an aarch64 host
and also `openssl-devel`, `elfutils-libelf-devel`, `dwarves` and
`perl-interpreter`:

```shell
./scripts/verify-kernel-build.sh --release 45 --work build/kernel-verify --compile
```

The gate does not link the kernel or run modpost; the COPR build is the first
full build.

### Binary RPMs of the support packages

`build-srpms.sh` can also build the binary RPMs of everything except the
kernel, which is what the QEMU E2E test installs:

```shell
sudo dnf install systemd-rpm-macros kernel-devel patch dotnet-sdk-10.0
./scripts/build-srpms.sh \
  --output build/e2e-srpms \
  --binary-output build/rpms \
  --packages "dragon-q8b-firmware dragon-q8b-boot dragon-q8b-overlays dragon-q8b-alsa-ucm dragon-q8b-fastrpc edl-ng dragon-q8b-edk2 dragon-q8b-qnn dragon-q8b-support"
```

## 3. COPR

COPR provides the build chroot and publishes the resulting RPM repository.

### Create the project

In the COPR web interface, create this project under your COPR username:

```text
<your-user>/dragon-q8b
```

Enable the `fedora-45-aarch64` chroot. Fedora 45 and aarch64 are intentional:
the Dragon Q8B is an ARM64 board and the repository is currently configured
for Fedora 45.

### Configure COPR authentication

Open the [COPR API page](https://copr.fedorainfracloud.org/api/), copy the
complete CLI configuration, and save it locally as:

```text
~/.config/copr
```

Protect the file because it contains an API token:

```shell
chmod 600 ~/.config/copr
copr whoami
```

Do not commit this file or paste its contents into an issue, pull request, or
chat.

### Submit locally

After the SRPM build completes, submit all packages with the repository's
dependency-aware helper:

```shell
./scripts/submit-copr-builds.sh \
  --project <your-user>/dragon-q8b \
  --chroot fedora-45-aarch64 \
  --srpm-dir build/srpms
```

The helper submits the kernel, firmware, boot, overlays, ALSA, FastRPC,
edl-ng, EDK2, and QNN packages first. It waits for those builds to finish
before submitting `dragon-q8b-kernel` and `dragon-q8b-support`.

COPR's [user documentation](https://docs.pagure.org/copr.copr/user_documentation.html)
also describes creating projects and submitting SRPMs with `copr-cli`.

### Publish with GitHub Actions

The included workflow is usually easier than building locally. In the GitHub
repository, add these Actions secrets under **Settings → Secrets and
variables → Actions**:

```text
COPR_OWNER  = your COPR username
COPR_CONFIG = complete contents of ~/.config/copr
```

Pushes to `main` that touch `config/`, `packaging/`, `scripts/`, `vendor/` or
the workflow itself build the affected packages, run QEMU E2E, and then
publish them to COPR. Merging a pull request is such a push, so merging
publishes. Pull requests themselves build and validate SRPMs and never
publish. You can also start a publish by hand via **Actions → Build and
publish Fedora Dragon Q8B packages → Run workflow**. The nightly vendor refresh
does not commit to `main`: it opens a pull request with the new pins, and
merging that pull request is what publishes. [maintenance.md](maintenance.md)
describes the refresh, the kernel gate and the publish rules.

The publish workflow builds in a Fedora 45 container, runs Fedora QEMU aarch64
E2E validation (`scripts/test-e2e-qemu.sh`) against locally built RPMs, then
submits the same SRPMs to `dragon-q8b`. QEMU is not a hardware substitute.

You can also run the QEMU E2E test locally:

```shell
./scripts/test-e2e-qemu.sh --copr <your-user>/dragon-q8b
```

## 4. Install on the Dragon Q8B

Enable your COPR repository on the board and install the support bundle:

```shell
sudo dnf copr enable <your-user>/dragon-q8b
sudo dnf install dragon-q8b-support
```

The bundled bootstrap script does the same after verifying that it is running
on the expected board, and can boot the new kernel once without making it the
default:

```shell
sudo ./scripts/bootstrap-fedora-dragon-q8b.sh \
  --copr <your-user>/dragon-q8b --trial-boot
```

Everything after that is the same as for the published packages:

- [README](../README.md#install): install options, first boot, and what the
  bootstrap script does and does not do.
- [kernel-and-boot.md](kernel-and-boot.md): trial boot, stock kernels and
  `dnf upgrade`.
- [firmware-updates.md](firmware-updates.md): firmware packages and the SPI
  NOR / EDK2 updater.
- [qnn.md](qnn.md): the Qualcomm QAIRT/QNN SDK.

## 5. Validate the hardware

After installing a kernel or firmware refresh, run:

```shell
sudo ./scripts/validate-runtime.sh
```

QEMU cannot prove physical Q8B peripheral support. What to test by hand is
listed in [hardware.md](hardware.md#validating-a-board).
