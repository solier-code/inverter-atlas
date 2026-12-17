# Build Inverter Atlas for Linux

[Project](../README.md) · [macOS app](macos.md) · [Windows app](windows.md) · [Testing](testing.md)

The Linux app shows the same three pages as the [macOS app](macos.md) — the firmware package bench, the reconstructed-C study and the 3D room — in a GTK 3 window using WebKit2GTK. It bundles only the generated browser pages; it contains no manufacturer firmware. Every decision in the reconstructed-C study comes from the shared C in [`src/app/study_cli.c`](../src/app/study_cli.c) and [`src/settings/settings.c`](../src/settings/settings.c), so results match the other platforms.

**Scope.** The independent implementation is partial. It covers 76 settings decisions for 8.32.121 and the E403 handler for 8.33.110. A byte-identical reassembly still contains vendor material, which is never bundled. The project makes no claim of a formally separated clean-room development process.

## Build and check

Install a C compiler, Make, Node.js 22+, and (for the window) GTK 3 and WebKit2GTK development packages. On Debian/Ubuntu:

```sh
sudo apt-get install build-essential libgtk-3-dev libwebkit2gtk-4.1-dev
```

From the repository root:

```sh
make linux-check
```

This builds the browser pages, builds the app into `dist/Inverter Atlas.linux/`, and runs the headless self-test (`--self-test`), which verifies the three bundled pages and the native controller decisions. The self-test needs no display, so it runs over SSH and in CI.

If GTK and WebKit2GTK are not installed, the build still produces a headless binary (the self-test and `--decision` work); install the two `-dev` packages to get the window.

## Run

```sh
"dist/Inverter Atlas.linux/InverterAtlas"
```

Use the title-bar switch to choose **Firmware package**, **Reconstructed C** or **3D room**. The firmware package mode asks for a local folder and loads only files whose SHA-256 matches [the manifest](../profiles/hesp.json); keep vendor files outside the repository.

## Headless decisions

The same binary answers a single decision without a window, for scripting or comparison:

```sh
"dist/Inverter Atlas.linux/InverterAtlas" --decision 58371 0 9 10 6000 55 50 1 2
```

The nine decimal inputs are register key, prior value, requested value, pending-queue depth, rated power, restart threshold, discharge floor, BMS word and variant. The output is a JSON array with the 8.32.121 result then the 8.33.110 result.
