# Why QNN is shown the SA8295P (soc_id 460)

`dragon-q8b-qnn exec` makes Qualcomm's QNN believe it runs on an SA8295P
instead of the board's SC8280XP, and gives every HTP graph 4 MB of VTCM.
This page records why, what was measured on a board, and what the choice
costs. Read it before changing `QAIRT_SOC_ID_OVERRIDE` or
`QAIRT_GRAPH_VTCM_MB`, or when a QAIRT update breaks `dragon-q8b-qnn verify`.

Findings are from a Dragon Q8B running Fedora 45 with QAIRT 2.53.40
(2.42.0 behaves the same), December 2026.

## The problem

QNN's HTP backend (`libQnnHtp.so`) identifies the SoC by the number in
`/sys/devices/soc0/soc_id` and looks it up in a table built into the library.
The entry decides the Hexagon architecture, the default and largest VTCM
size (the NPU's fast on-chip memory), how many HVX vector threads graphs
use, and how many HTP devices QNN reports.

The SC8280XP reports 449. The Linux builds of QAIRT have no entry for it, so
the backend stops with `No Snapdragon SOC detected` and
`qnn-platform-validator` reports `Unknown Snapdragon Model`. Only Qualcomm's
Windows builds know this SoC (SoC model 37, "SC8280X"). No setting or
environment variable selects the SoC on Linux; `QNN_FORCE_FIREWHEEL_SOCID`
has no effect. SDK tools that read the number themselves, such as
`qairt-quantizer`, exit with status 1 and no message on 449.

The only way in is to show QNN a different number. The compatibility library
(`packaging/qnn/dragon-q8b-qnn-compat.c`), preloaded by
`dragon-q8b-qnn exec`, answers reads of that one file with
`QAIRT_SOC_ID_OVERRIDE`.

## The candidates

The board's CDSP is a Hexagon v68 with 4 MB of VTCM (FastRPC reports
`avaible VTCM size 4194304 bytes`) and four HVX threads. Every soc_id from 1
to 1000 was tried against QAIRT 2.53.40; these are the ones QNN maps to a
v68 SoC:

| soc_id | SoC | QNN's VTCM | HTP devices | On this board |
|---|---|---|---|---|
| 460 | SA8295P (the same silicon) | 8 MB | 2 | Works when graphs use at most 4 MB |
| 461 | SA8540P | 8 MB | 2 | Device creation fails (error 1004) |
| 475 | SM7325 | 2 MB | 1 | Works |
| 497, 498, 575, 576 | QCS6490 family | 2 MB | 1 | Works |

Under 497, QNN uses 2 MB and two HVX threads, and nothing raises either:
graphs that ask for more than 2 MB are rejected ("VTCM size ... not
supported"), a 4 MB device description is accepted but ignored, and a graph
that asks for four HVX threads still runs on two.

Under 460, QNN uses four HVX threads and accepts 4 MB. Its default is the
SA8295P's 8 MB, though, so a graph that does not set a size is prepared for
memory the CDSP does not have and fails when it runs (error 6020 during
preparation on the DSP, 6001 for the execution).

## Measurements

ResNet-50 v1 (`resnet50-v1-12.onnx` from the ONNX model zoo), converted and
quantized to 8 bits with the SDK's `qairt-converter` and `qairt-quantizer`,
run with `qnn-net-run --perf_profile burst` and the HTP backend extension
loaded. The figures are QNN's average accelerator execution time per
inference; each setting ran two or three times, interleaved, with run-to-run
differences under 1%. All settings produced bit-identical outputs.

| soc_id | Graph VTCM | HVX threads | 224×224 input | 512×512 input |
|---|---|---|---|---|
| 497 | 2 MB | 2 | 1110 µs | 4041 µs |
| 460 | 2 MB | 4 | 1077 µs | 3955 µs |
| 460 | 4 MB | 2 | 983 µs | 3132 µs |
| 460 | 4 MB | 4 | **950 µs** | **2968 µs** |

With 460 and the 4 MB default added by the compatibility library, the
512×512 model ran in 2970 µs without any VTCM setting of its own, and in
2964 µs from a context binary prepared on the board with
`qnn-context-binary-generator`.

The 4 MB of VTCM brings most of the gain; the two extra HVX threads add 3-5%.
The gain grows with the size of the layers, so higher-resolution detection
and segmentation models benefit most.

## The decision

Show QNN soc_id 460 and give every HTP graph that does not set a VTCM size
4 MB (`QAIRT_SOC_ID_OVERRIDE=460`, `QAIRT_GRAPH_VTCM_MB=4` in
`/usr/lib/dragon-q8b/qnn.conf`), and fall back to 497 when that cannot be
done (`QAIRT_SOC_ID_FALLBACK=497`). Programs get the board's full VTCM and all
four HVX threads without changes, which is 14-27% faster on the model above
than the QCS6490 alternative.

### How the VTCM default is added

QNN applications load the backend with `dlopen()` and take its functions
from the table that `QnnInterface_getProviders()` returns; `libQnnHtp.so`
exports no other way to create a graph. The compatibility library wraps
`dlopen()`. When a loaded library provides `QnnInterface_getProviders()`, it
replaces `graphCreate` in the HTP backend's table with a wrapper that appends
a VTCM size of `QAIRT_GRAPH_VTCM_MB` to the graph's configuration, unless
the program already sets one (in megabytes or bytes). The table is a single
object per process, so everything that uses the backend, including
`libQnnModelDlc.so` and the SDK tools, goes through the wrapper.

The library declares the few QNN structures it touches itself
(`packaging/qnn/dragon-q8b-qnn-abi.h`), because Qualcomm's headers cannot be
redistributed. QNN keeps them binary compatible within API version 2, and
the library refuses to change a table that does not look as expected: the
API major version must be 2, and the `graphCreate` entry must point into the
backend library that provided the table. `DRAGON_Q8B_QNN_DEBUG=1` reports on
stderr what it changed.

If it cannot change the table, it answers later reads of the soc_id with
`QAIRT_SOC_ID_FALLBACK` (497) instead and says so on stderr, so the program
runs with the QCS6490's 2 MB rather than failing. That works because QNN's
HTP backend reads the soc_id when the program creates the backend, after
loading it (checked on the board).

## What it costs

- **A dependency on QNN's ABI.** If a QAIRT release changes the interface
  table, the library leaves it alone and programs fall back to 497, with
  2 MB and two HVX threads. `dragon-q8b-qnn verify` runs
  `dragon-q8b-qnn-check`, which loads the backend as applications do, and
  warns when `graphCreate` does not go through the wrapper; it then
  validates the fallback.
- **Only programs that load the backend with `dlopen()` get the default.**
  That covers QNN's tools and sample applications and programs written as
  QNN's documentation describes. A program linked against `libQnnHtp.so` at
  build time still gets the soc_id but must set the VTCM size of its graphs
  itself (4 MB at most). SNPE and the newer QAIRT C API (`libQairtHtp.so`)
  were not tested.
- **A program that asks for more VTCM fails.** Configurations written for
  the SA8295P may ask for 8 MB; on this board the limit is 4.
- **QNN reports two HTP devices**, as the SA8295P has. Every test used
  device 0, the default; device 1 was not tested.
- **Context binaries are tied to the SoC.** Prepare them on the board, or
  for the SA8295P (SoC model 39) with at most 4 MB of VTCM. Binaries
  prepared for the QCS6490, for example on the board before this change,
  or for other SoCs, need to be prepared again. Binaries for SC8280X (SoC
  model 37) were not tested.

## Using the QCS6490 settings throughout

The automatic fallback only covers a QAIRT release whose interface table
cannot be changed. If a program misbehaves with two devices, or you want
the same SoC for every program regardless, set both values in
`/etc/dragon-q8b/qnn.conf`:

```shell
QAIRT_SOC_ID_OVERRIDE=497
QAIRT_GRAPH_VTCM_MB=
```

QNN then uses 2 MB and two HVX threads and needs nothing added to graphs.
Leaving `QAIRT_GRAPH_VTCM_MB=4` with 497 does not work: QNN rejects 4 MB for
the QCS6490.

## When to revisit

- A QAIRT update whose Linux build knows soc_id 449: drop the override and
  measure again.
- `dragon-q8b-qnn verify` warns about the fallback after a QAIRT update:
  compare the interface in the new `QnnInterface.h`, `QnnGraph.h` and
  `HTP/QnnHtpGraph.h` with `dragon-q8b-qnn-abi.h`.
- To repeat the measurements, convert a model as in
  [qnn.md](qnn.md#converting-models-on-the-board) and run `qnn-net-run` with
  `--perf_profile burst`, `--profiling_level basic` and a `--config_file`
  that loads `libQnnHtpNetRunExtensions.so` (`vtcm_mb` and `hvx_threads` go
  in its `graphs` section); `qnn-profile-viewer` prints the averages.
