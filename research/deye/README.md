# Deye · firmware family

[Project](../../README.md) · [SRNE HESP study](../hesp/README.md) · [Grid selection](grid_select.c) · [Modbus CRC](modbus_crc.c) · [Footer checker](footer.c) · [Fingerprints](../../profiles/deye.json)

**Question.** What does the public Deye firmware archive contain, on which processors do the images run, what is structurally shared with the SRNE HESP family, and how does the main controller select its grid standard?

This page records the inventory, an independently verified update-container format, the processor architecture of each image class, and a first reconstructed controller behavior (grid-standard selection, below). Further behavior recovery (Modbus dispatch, settings map) is an open task below.

## Provenance and authorization

The files were studied from the third-party archive [`Mights001/DeyeFirmware`](https://github.com/Mights001/DeyeFirmware) at commit `a97c3d2`. That archive carries **no license** and its own README states it is unofficial and not authorized by Deye. The project maintainer analyzes these images as the owner of Deye equipment, working from a copy the archive made public; redistribution rights for the firmware itself are unresolved. Accordingly this repository contains **no firmware bytes, disassembly, or decoded tables** — only SHA-256 fingerprints, short version and model labels copied from the archive, an independently authored container check, and our own observations. The labels are the archive's; they do not establish what hardware an image runs on.

> Loading firmware intended for a different model or hardware revision can destroy an inverter and is a safety hazard on a grid-tied unit. Nothing here was tested on hardware, and nothing in this repository is a replacement firmware image.

## Inventory

186 `.bin` images, grouped by the archive's own folders. Component roles are read from the folder and filename convention `MCU2_…` (main controller) and `MCU1-…` (HMI/display). Fingerprints for every file are in [`profiles/deye.json`](../../profiles/deye.json).

| Archive class | Images | Role | Processor (this study) |
|---|---:|---|---|
| Controller / 3PH / LV | 38 (33 distinct) | Main controller `MCU2`, labeled **SG12KLP3** `V200x` | **TI C28x** — verified |
| Controller / 3PH / HV | 28 | Main controller `MCU2`, labeled **SG15KHP3** `V300x`, **SG50KHP3** `V310x`, **SG80KHP3** `V340x` | **TI C28x** — verified on SG15KHP3 |
| Controller / 1PH / LV | 16 | Main controller `MCU2`, single-phase | C28x instructions present; load base unresolved |
| HMI | 72 | Display/UI `MCU1`, `C0xx` | **ARM Cortex-M** (STM32-class) — verified |
| HV / LV Deye Akku | 19 | Battery BMS | not yet classified |
| EV Charger, Smart Tx, loggers | 16 | Peripheral / connectivity | not yet classified |

The SG12KLP3 low-voltage controller is the most represented program (33 distinct releases, `V200x-1121` through `-1184`) and is the focus of the controller work below. Two labeled releases are byte-identical to another in the set (`1128` ≡ `1128-230201`; `1172` ≡ `1172-Austria`), confirmed by SHA-256.

## Update container (verified)

**Observed.** Controller, HMI, battery, EV-charger and Smart Tx images end in an 11-byte footer: three descriptor bytes, a 32-bit big-endian length `L`, and a 32-bit big-endian CRC-32 (standard reflected polynomial `0xEDB88320`) computed over the first `L` bytes. The CRC was recomputed independently for every image.

| Class | Footer CRC matches | Notes |
|---|---|---|
| Controllers (all phases) | 79 / 79 | On 3PH HV, the first descriptor byte is `0x30`/`0x31`/`0x34`, aligning with the `V300x`/`V310x`/`V340x` labels (inferred). |
| HMI | 71 / 72 | `C386-LoraNEW-0928-CK` does not use this layout. |
| Battery, EV charger, Smart Tx | matches | — |
| Loggers / Wi-Fi | — | Different layout; two `…_crypt.bin` images are encrypted. |

A matching CRC is an **integrity** check over the payload, not a signature: it establishes neither publisher authenticity nor that an update would be accepted by a bootloader. The included [`footer.c`](footer.c) reports this footer for a local file and self-tests on synthetic data; it never writes or repairs an image.

### Reproduce

```sh
make deye
```

This builds and runs the footer self-test (`footer --vectors`) with no vendor files. To inspect a local image you are authorized to analyze: `./dist/footer /path/to/image.bin`.

## Controller (SG12KLP3, verified observations)

All addresses are C28x **word** addresses; the image base word is `0x84000`, matching the SRNE convention.

**Observed.** Each SG12KLP3 image begins at word `0x84000` with a long branch (`LB`) into a routine that is the canonical TI C28x boot sequence (`MOV @SP,#0xC000`, `SETC OBJMODE`, `CLRC AMODE`, `SETC M0M1MAP`, `SETFLG`, `MOVW DP,#0`…), i.e. `c_int00`. The SG15KHP3 high-voltage controller shows the same structure. This identifies the main controller as a TI C2000 (C28x) device, the same core family as the SRNE HESP main application.

**Derived.** The labeled release number appears once in the image as a single little-endian word for most releases (e.g. `0x1175` in `…-1175-…`), sitting in startup data; the value `0x1150` also occurs incidentally elsewhere, so this is a weak identifier only.

**Not established.** Exact chip part number and memory map, instruction/byte coverage, the Modbus register dispatch, the settings/EEPROM map, and fault logging.

## Grid-standard selection (SG12KLP3)

The first recovered controller behavior. A routine at word `0x09629F` in the V200x-1175 image selects the active grid standard. It reads a requested standard id, compares it with the id currently applied, and decides whether to re-apply a profile. When it applies one it dispatches through a jump table (base `0x0A9328`) to a per-standard initializer that fills the grid-protection parameter tables and sets a "loaded" flag.

**Verified decision (1175).** Reconstructed independently as [`grid_select.c`](grid_select.c) and checked against the original instructions on a fail-closed C28x emulator over **84 cases** (requested id 0–37 plus 0x40, 0xFF, 0x100, 0x1175; applied id equal and not equal), with zero mismatches:

| Condition | Result |
|---|---|
| requested == current, no re-init guard | No change; no profile re-applied |
| requested ≠ current, requested ≤ `0x23` (0–35) | Store current := requested, dispatch the profile |
| requested ≥ `0x24` | Out of range: the id is still stored, but no profile is applied |

The per-standard threshold values (voltages, frequencies and trip times the initializers write) are vendor data and are deliberately **not** reproduced here; `grid_select.c` encodes only the accept/dispatch logic. The re-init guard that forces re-application of an unchanged id is modeled as a boolean; its exact sentinel words are unresolved.

**Cross-release range.** The accepted-id ceiling (the `CMPB AL,#n` bound before the jump table) grows across releases — the same shape as the SRNE E403 range growth. Read from the identical dispatch idiom; emulator-verified for 1175 only.

| Release | Bound | Grid standards accepted |
|---|---|---|
| V200x-1121 | `0x11` | 18 (ids 0–17) |
| V200x-1150 | `0x17` | 24 (ids 0–23) |
| V200x-1175 | `0x23` | 36 (ids 0–35) |
| V200x-1183 | `0x27` | 40 (ids 0–39), tentative — a second nearby dispatcher uses `0x1f` |

### Reproduce

`make deye` builds and runs `grid_select --vectors`, printing the decision table with no vendor files. Checking it against an original image is a private step: disassemble `0x09629F` and emulate it with controlled requested/current ids, as recorded above.

**Not established.** The per-standard parameter values, the names of the standards each id maps to (the archive's notes mention Austria OVE R25 and German VDE4105), persistence of the stored id, and the exact re-init guard. The bound for 1121, 1150 and 1183 is read from disassembly, not independently emulated.

## Register-write path (SG12KLP3)

How a Modbus holding-register write reaches storage, traced from the frame handler inward. One layer is reconstructed and verified; the rest is characterized but stateful.

**Frame integrity — reconstructed and verified.** Every register read (function `0x03`) and write (`0x06`, `0x10`) frame is checked by the routine at word `0x09AB38`, a standard Modbus RTU CRC-16 (initial `0xFFFF`, reflected polynomial `0xA001`, no final inversion). A frame is accepted when the CRC taken over the frame including its two appended CRC bytes (low byte first) is zero. Reconstructed as [`modbus_crc.c`](modbus_crc.c) and checked against the original routine on a fail-closed emulator over **64 buffers** (plus the self-check frame), zero mismatches; it also reproduces the canonical check value `0x4B37` for `"123456789"`.

**Address routing — partly recovered.** An accepted write carries a register address (assembled from two frame bytes) and a value. A chain of range gates (`addr = base+offset; CMP #hi,HI→skip; CMP #lo,LOS→skip`) routes the address to a parameter group; each group loads its current block (`PREAD` from flash into RAM), applies the new field, and calls the field writer. One handler (word `0x08DB62`) gates a **contiguous writable block, holding registers 260–430 (`0x104`–`0x1AE`)**, in four adjacent field groups:

| Group gate | Writable registers (inclusive) |
|---|---|
| `0x08DB62` | 260–310 (`0x104`–`0x136`) |
| `0x08DB9F` | 311–336 (`0x137`–`0x150`) |
| `0x08DBD3` | 337–350 (`0x151`–`0x15E`) |
| `0x08DC0C` | 351–430 (`0x15F`–`0x1AE`) |

These bounds are read directly from the `CMP` constants, so the block is reliable; the register numbers are the Deye Modbus map (interoperability data), while the per-field limit values applied inside each group are not reproduced. This is **one handler's band, not the complete writable map**: other registers are validated by different idioms (single compares, equality checks, table lookups), and a full per-address sweep by emulation was not achievable because the handler reads broad global state the fail-closed emulator cannot supply (it stops on the first unprovided global). Enumerating the remaining handlers is open.

**Storage — characterized, not reconstructed.** The field writer at `0x09C446` (153 call sites) does not simply assign memory: it drives an I²C/SPI EEPROM through a device-command sequence (status-bit busy-wait on peripheral page `0x1CC`, device words such as `0x6620`/`0x6E20`) with read-back and a bounded retry. Because it depends on peripheral state, the emulator stops fail-closed inside it, so it is described rather than executed. The per-field limit values it enforces are vendor data and are kept private.

### Reproduce

`make deye` builds and runs `modbus_crc --vectors` (and the grid selector) with no vendor files. Checking the CRC against an original image is a private step: emulate `0x09AB38` with a buffer and length, as recorded above.

**Not established.** The complete writable-address map, the per-field limits, which registers persist to EEPROM versus a RAM mirror, and the exact retry/verify policy of `0x09C446`.

## HMI (verified observation)

**Observed.** HMI (`MCU1`) images open with an ARM Cortex-M vector table: word 0 is an initial stack pointer in `0x2000_0000` SRAM, and the exception vectors point into `0x0800_0000` flash with the Thumb bit set (42 of the first 47 entries). The reset handler disassembles as valid Thumb-2.

**What this contradicts.** The Deye HMI is **not** the DWIN T5L 8051 display used by SRNE HESP (whose `T5L51.bin` begins with an 8051 `LJMP`). The two families do not share a display subsystem, despite both being inverter HMIs.

## Comparison with SRNE HESP

| Aspect | SRNE HESP | Deye | Shared? |
|---|---|---|---|
| Main controller core | TI C28x (F28377S-labeled) | TI C28x | Yes (same core family) |
| Image base word | `0x84000`, `c_int00` boot | `0x84000`, `c_int00` boot | Yes |
| Display/HMI | DWIN T5L (8051) | ARM Cortex-M (STM32-class) | **No** |
| Update container | not characterized here | 11-byte footer + CRC-32 | Deye-specific (so far) |

The shared C28x core means the project's recovery tooling and the C28x analysis approach transfer to the Deye controllers. The display and update-container layers do not transfer.

## Limits and open questions

1. **Controller behavior.** The grid-standard selector and the register-write frame CRC are reconstructed; next is the writable-address routing map and the EEPROM field writer's limit/retry policy (both characterized above), and the per-standard parameter tables (kept private) so a specific standard such as Austria R25 can be told from German VDE4105.
2. **Cross-release.** Emulator-verify the selector bound for 1121, 1150 and 1183 (currently read from disassembly), and resolve the 1183 ambiguity, to confirm the accepted-range growth the way the SRNE E403 study did.
3. **1PH controllers.** Resolve the load base/entry; the reset branch target lies outside the image at the `0x84000` assumption.
4. **HMI.** Identify the specific Cortex-M part and whether the `MCU1` `C0xx` versioning corresponds to the SG12KLP3 bundles the archive documents.
5. **Battery/logger images.** Classify the BMS and logger architectures.

The architecture claims here rest on boot-sequence and vector-table evidence and a community-made, unverified C28x disassembler; none is a substitute for bench measurement.
