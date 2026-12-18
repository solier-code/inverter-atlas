# Inverter Atlas

**An open-source project for reverse engineering solar inverter firmware.** Our goal is to document firmware across manufacturers, explain what changes between releases, and publish readable source for the behavior we can verify.

[Research notebook](docs/findings.md) · [Source reconstruction](docs/recovery.md) · [Version comparison](research/hesp/README.md) · [Contributing](CONTRIBUTING.md)

![SRNE HESP 8.32.121 main image. Of 475,136 bytes, assembly accounts for 305,546, startup records for 5,788 and other data for 163,802.](docs/banner.svg)

## How the research works

1. **Decompile privately.** The [recovery tools](docs/recovery.md) take your own local firmware and split it into assembly, startup records and data. They then reassemble these and compare the rebuild with the original, byte for byte. All six SRNE programs rebuild byte-identically. This output stays on your machine and is never published.
2. **Reimplement in a clean room.** From the documented behavior we write new C that contains no vendor code, and publish it here under the MIT license. For example, [profile.c](research/hesp/profile.c) reimplements the 8.33 grid profile handler.
3. **Test against the original.** An instruction interpreter runs the original routine locally on the same inputs as the clean-room code and compares the results. The grid profile handler matches on 396 cases per release, and the broader settings model on 57,456.
4. **Record what is still unknown.** Byte coverage shows that a rebuild reproduces the input. It does not show that every instruction is understood. Unresolved behavior goes in the [open questions](docs/architecture.md#open-research-questions).

Nothing built from this repository is validated for installation on an inverter.

## Research coverage

The first family under investigation is **SRNE HESP**. Each release contains a main controller application, a grid controller application and a display program. The project tracks them together by [SHA-256 fingerprint](profiles/hesp.json).

| Release | Main controller | Grid controller | Display | Static reconstruction |
|---|---|---|---|---|
| `hesp-832` | 8.32.121 | 1.07 | 5.34.27 | 3 of 3 byte-identical |
| `hesp-833` | 8.33.110 | 1.09 | 5.34.16 | 3 of 3 byte-identical |

The reconstruction preserves unclassified bytes alongside assembled instructions and decoded startup records. A byte match confirms that the reconstruction reproduces the input. The original high-level source, symbols and hardware calibration remain unavailable. Conflicting model identifiers in the second package also leave its exact board revision open.

A second family, **Deye**, is under investigation. The [Deye report](research/deye/README.md) inventories a public firmware archive, verifies its update-container format, identifies the processor of each image class, and reconstructs its first controller behaviors. The model names below are the archive's own labels; **no image was tested on hardware, and a label does not establish that a file runs on, or is safe for, a given unit.**

![Deye archive composition: of 186 firmware images, 79 are C28x controllers, 72 are ARM HMI displays, 19 are battery BMS images and 16 are peripheral or logger images.](docs/deye-banner.svg)

**Status.** Verified: the update-container CRC-32, the SG12KLP3 grid-standard selector (clean-room C, 84/84 cases), and the Modbus RTU frame CRC-16 (64/64). Partly recovered: a contiguous writable-register block (holding registers 260–430). Open: the complete writable map, the per-standard parameter tables, the ARM HMI, and the single-phase controllers' load base.

| Archive label | Main controller `MCU2` | Display `MCU1` | Verified processor |
|---|---|---|---|
| SG12KLP3 (3-phase LV) | `V200x`, 33 releases | `C0xx` | Controller: TI C28x · HMI: ARM Cortex-M |
| SG15KHP3 / SG50KHP3 / SG80KHP3 (3-phase HV) | `V300x` / `V310x` / `V340x` | `C0xx` | Controller: TI C28x |
| Single-phase LV | `MCU2_…`, 16 images | — | C28x instructions; load base unresolved |

The Deye controllers share the TI C28x core and boot layout with SRNE HESP, so the recovery tooling transfers; the ARM display and the CRC-32 update container do not. The first controller behavior is reconstructed: the SG12KLP3 [grid-standard selector](research/deye/grid_select.c), whose accepted-id range grows across releases much as the SRNE E403 range does.

## Case study · Grid profile selection

What happens when the controller receives a new grid profile? Tracing register `0xE403` revealed two changes in the main application.

| Handler behavior | 8.32.121 | 8.33.110 |
|---|---|---|
| Profile IDs accepted with an empty queue | 0–23 | 0–26 |
| Notifications when changing from profile 0 to 9 | `E403`, then `E20F` | `E403` only |
| Handler address in C28x words | `0x09216E` | `0x09253E` |

The [case study](research/hesp/README.md) follows the dispatch table into both handlers. We compared the [C reconstruction](research/hesp/profile.c) with the original instructions on **396 test cases per release**. The result describes setting validation and queued changes. It does not establish which grid standards a physical unit supports.

### Reproduce the comparison

With Make and a C99 compiler, run this from the repository root.

```sh
make research
```

This prints the reconstructed decisions side by side. It requires no vendor files, browser or attached hardware. To check the original instructions yourself, follow the [private verification procedure](research/hesp/README.md#verify-against-the-applications).

## Reconstruct a release

The [Ghidra workflow](docs/recovery.md) starts from three local application images. It identifies entry points and RAM copies, separates instructions from startup records and other data, and checks each rebuilt program against the input. For a first pass, run the following with Python 3.10+ and a new output directory outside the checkout.

```sh
python3 -B tools/recover.py hesp-832 "/path/to/extracted-release" ../private-preflight --prepare
```

This step checks the three fingerprints and prepares the memory maps without Ghidra. Keep the output private.

## Follow the evidence

| Research question | Start here |
|---|---|
| Where does execution start, and what moves into RAM? | [Entry points and startup](docs/findings.md#startup-and-processor-differences) · [Ghidra analysis](tools/recovery/Recover.java) |
| How do register writes reach memory? | [Address maps and queues](docs/findings.md#serial-memory-and-configuration) · [C99 implementation](src/settings/settings.c) |
| How does the panel select pages and read faults? | [Display records](docs/findings.md#display-resources-and-navigation) · [Fault history](docs/findings.md#grid-limits-history-and-energy) |
| Can the programs be rebuilt from local inputs? | [Recovery procedure](docs/recovery.md) · [Analysis scripts](tools/recovery/) |
| Which conclusions still need measurements? | [Evidence and open questions](docs/architecture.md) |

The broader settings study covers 76 register decisions in 8.32.121. Its C implementation agreed with the instruction interpreter on 57,456 test cases. Extending that comparison to other releases is an open research task.

## Validation tools

**Build the local desktop app** — [macOS](docs/macos.md) (`make mac-check`), [Linux](docs/linux.md) (`make linux-check`) or [Windows](docs/windows.md) (`tools/build-windows.ps1`). Choose **Firmware package** to load verified original or reassembled programs. Choose **Reconstructed C** to test recovered settings logic without vendor files. All three share one C decision core, so results match; the source implementation covers selected routines only.

Run `make test` for the public regression suite and `make audit` to review the source distribution. The [optional simulator](docs/testing.md#interactive-simulator) helps examine display traffic, selected routines and startup traces. Its electrical model runs separately from the controller programs. No physical inverter is required.

## Contributing

Local analysis and public distribution are separate steps. You can study user-supplied files offline without adding them to this repository. A missing redistribution license or a manufacturer disclaimer alone does not trigger a project approval requirement. Keep firmware and generated listings private and review any proposed public contribution against the [publication policy](SECURITY.md).

Contributions can start with a single documented register, a corrected address, or a reproducible finding from another family. See the [research contribution guide](CONTRIBUTING.md) and [instructions for coding agents](AGENTS.md).

[MIT license](LICENSE) for the contributed code, documentation and drawing. Firmware, extracted assets and private reconstruction outputs are excluded. Inverter Atlas is independent of the manufacturers it studies.
