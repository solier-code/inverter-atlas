# HESP · Grid profile selection across releases

[Project](../../README.md) · [Firmware notebook](../../docs/findings.md) · [C source](profile.c) · [Test vectors](../../tests/hesp/profile.cjs)

**Question.** Does a write to register `0xE403` have the same effect in both main controller releases?

**Finding.** Version 8.33.110 accepts three additional profile IDs. The 8.32.121 handler also queues a change to `0xE20F` when the profile changes to 9. The 8.33.110 handler only queues the profile ID in the same test. Both handlers check the proposed value before checking queue depth.

## Locate the decision

All addresses in this table are C28x **word addresses** in the main processor's address space. Register IDs are protocol identifiers. Each column belongs to a separate [matched release](../../profiles/hesp.json).

| Landmark | 8.32.121 | 8.33.110 |
|---|---|---|
| Settings dispatcher | `092007` | `0923F0` |
| Key table base | `0890CC` | `089034` |
| Branch table base | `0ADDC4` | `089D16` |
| Selected handler | `09216E` | `09253E` |
| RAM word for E403 | `00CB5F` | `00CB6B` |
| Queue depth reader | `0ADC59` | `0AFA7F` |
| Notification routine | `0AD5DC` | `0AF403` |

The [instruction runner](../../src/hesp/controller.js) resolves each key to the first matching branch pointer. The comparison test checks the pointer, the execution trace and the RAM destination. This matters because the handler moved between builds.

The earlier handler rejects values starting at 24. The later handler uses 27. Both reject an otherwise valid request when more than ten changes are pending. Only then do they compare the request with the current setting. A successful return can therefore mean that nothing changed.

## Reproduce with public source

Run `make research` with Make and a C99 compiler. The program invokes the [existing 8.32 settings model](../../src/settings/settings.c) and a [8.33 profile function](../../src/settings/settings.c) scoped to this handler. The test uses variant 2. Initial values, requested values and queue depths below are decimal.

| Prior | Requested | Pending | 8.32.121 | 8.33.110 |
|---:|---:|---:|---|---|
| 0 | 9 | 10 | E403 = 9, then E20F = 1 | E403 = 9 |
| 9 | 9 | 10 | Unchanged | Unchanged |
| 0 | 24 | 0 | Out of range | E403 = 24 |
| 0 | 26 | 0 | Out of range | E403 = 26 |
| 0 | 27 | 0 | Out of range | Out of range |
| 0 | 24 | 11 | Out of range | Queue busy |

The last row distinguishes two possible causes of rejection in a single experiment. Version 8.32.121 returns status 3 before it checks queue depth. Version 8.33.110 accepts the numeric range and returns status 4 at the queue check. Status 0 denotes completion, including an unchanged setting.

The [Mac app](../../docs/macos.md) runs these same C decisions from an interactive form.

## Verify against the applications

Use a local copy of each [release set](../../docs/testing.md#select-a-private-package) and Node.js 22 or later. Run these commands from the project root. They use the local instruction interpreter without launching a browser.

```sh
ATLAS_ID=hesp-832 ATLAS_DIR="/path/to/first-package" make verify-profile
ATLAS_ID=hesp-833 ATLAS_DIR="/path/to/second-package" make verify-profile
```

The test evaluates 33 requested values (0 through 28, 255, 256, 265 and 65535), two prior IDs (0 and 9), two initial E20F values (0 and 1) and three queue depths (0, 10 and 11). Each release passed all **396 cases** for return status, resulting values, queue depth and ordered notifications. The extra values above 255 check that a truncated low byte cannot silently select a valid profile.

## Where the E20F update went in 8.33.110

The earlier "next question" — whether a downstream path applies the missing E20F change on 8.33.110 — now has a traced answer. All addresses are C28x word addresses.

**Observed.** 8.33.110 does not emit E20F from the E403 register handler. Instead a profile-change detector inside a looping task (enclosing routine `0x09E700`, comparison at `0x09E9BF`) compares the live E403 word `0xCB6B` with a shadow word `0x11B11`. When they differ it calls the profile initializer `0x0A3D7B` with the new profile ID, then rewrites the shadow at `0x09EA3A`. The initializer sets E20F for profile 9 (via helper `0x0AEF13`) and for profile 13, through the 8.33 notifier `0x0AF403`. The 8.32.121 initializer `0x0A4614` has the same shape but writes E20F for no profile, because 8.32 already emits it from the register handler at `0x092195`. So a register write of E403 = 9 raises E20F = 1 on both releases: immediately on 8.32, and on the next detector pass on 8.33 (which also covers profile 13).

**Derived.** The relocation means any internal path that changes the E403 word — not only the register handler — now triggers the E20F update on the next detector pass. Neither release clears E20F when the profile leaves 9.

**Disproven as an invariant.** "E403 = 9 always implies E20F = 1" does not hold for every path on 8.33. In the factory-configuration routine `0x09F96F`, the segment at `0x09FB2B` sets E403 = 9 for a set of model codes (read from word `0xCAB2`) and the subsequent comparison against profile 13 is dead code; when the word at settings offset `0x1B3` is zero it then calls the defaults routine `0x0ABDB6`, which writes the E20F word to 0 with no notification. The saved result is then E403 = 9 with E20F = 0.

**Method and limits.** Traced by static disassembly and confirmed on a fail-closed C28x p-code emulator calibrated against the 396-case handler result (792 calibration cases, zero mismatches). The emulator uses a community-made, unverified C28x language model and modeled inputs for words outside the supplied image; it is not a bench measurement. The addresses, the dead comparison and the model-code gating still want independent confirmation, and no clean-room reimplementation of the initializer has been published yet.

## Limits and next question

This experiment ends at the handler's return. The queue contains keys for later processing. The test does not establish persistent storage, a physical relay response, grid compliance, or the names of the additional profiles. The next question is a clean-room reimplementation of the 8.33 profile initializer and change detector, tested against the original instructions the way [profile.c](profile.c) tests the register handler, so the relocation finding above carries a public regression test rather than a traced description alone.
