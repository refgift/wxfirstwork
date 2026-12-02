<img width="1100" height="734" alt="screenshot-2026-12-02_07-24-44-wxfirstwork" src="https://github.com/user-attachments/assets/b13464fe-c223-4004-a6fb-54f5bc17ab09" />

# `wxfirstwork` — Golden Candlestick Protector
- An open system controls reality

A modern **C++23 + wxWidgets 3.4** rewrite of `wxfirstwork` (Copyright 2013 Larry Bruce Daniel, Atlanta, Georgia), preserving the **"First Work"** desktop GUI, Linux & Haiku OS portability, and the **"Show Off C++"** craftsmanship under the **Principle of Local Certainty**.

## Guiding Principle: "An open system controls reality"

This maxim is derived from **Norbert Wiener**'s *Cybernetics: Or Control and Communication in the Animal and the Machine* (1948)—the companion discipline to Claude Shannon's information theory (1948)—and its central insight that **"the machine controls like the animal."**

1. **Control in the animal and the machine (Wiener, 1948):** Living organisms do not merely react blindly; they maintain order against entropy by continuously sensing their surroundings, recognizing meaningful conditions, and issuing timely corrective actions. Wiener showed that a machine wired into the same **sense → recognize → act** feedback loop exercises control by the same principle as a living organism.
2. **Open systems vs. closed systems:** A *closed* system is cut off from its environment and drifts passively toward disorder. An *open* system continuously exchanges information and energy with its environment—reading live external input rather than running in isolation.
3. **Derivation in `wxfirstwork`:** Because `wxfirstwork` operates as an open feedback loop—continuously sampling live hardware entropy (`rdrand`), recognizing target states (`2 -> 6 -> 8` Candlestick, then `1 -> 8 -> 6` Endangerment), and responding with disciplined output timing (`transmit(IRON)`)—it follows Wiener's cybernetic loop from observation to timed action: **an open system controls reality.**

## Preserved Detector & Transmit Semantics

The verified core detector and transmit timing are preserved verbatim from the original `wxfirstwork.cpp`:

- **Hardware RNG (`rdrand`)**: Executes `1: pause; rdrand %0; jae 1b` directly on x86/x86-64 CPUs (checked via `CPUID` at startup).
- **Mod-9 reduction (`reduce`)**: Maps `0 -> 0` and any `n > 0` to `(n % 9 == 0) ? 9 : (n % 9)`.
- **Two-stage state machine (`Detector`)**:
  1. **Candlestick (`2 -> 6 -> 8`)**: Watches for non-contiguous `2`, then `6`, then `8`; announces `CANDLESTICK`, executes `PAUSE`, and locks into Stage 2.
  2. **Endangerment (`1 -> 8 -> 6`)**: Watches for non-contiguous `1`, then `8`, then `6`; announces `ENDANGERMENT`, executes `PAUSE`, calls `transmit(IRON)` (`IRON = 71`), waits `1 s`, clears the status banner, and resumes Stage 2.
- **Exact transmit timing (`transmit_pulse`)**:
  - Uses `[[maybe_unused]] static volatile int A` with `std::atomic_signal_fence(std::memory_order_seq_cst)` so `-O2`/`-O3` cannot eliminate or reorder any store:
  - `A = 0` → `110 µs` (`nanosleep`) → `A = 71` → `110 µs` (`nanosleep`) → `A = 0` → `1 s` (interruptible via `std::stop_token` on Stop/Close).

## Modern C++23 & wxWidgets Architecture

- **Strict Core / UI separation**: `src/core/` (`detector`, `hardware`, `engine`) and `src/gui/view_model.*` have **zero wxWidgets dependencies**, keeping headless unit tests and ASan/UBSan runs fast and clean.
- **Thread-safe GUI marshaling**: Eliminates the original cross-thread `SetValue()`/`Refresh()` UB, non-atomic `finished` race, and detached `new std::thread` leak using `std::jthread`, `std::stop_token`, immutable `EngineSnapshot` value transfers, and coalesced `wxQueueEvent` (`wxThreadEvent`) notifications.
- **Modernized "First Work" GUI**: Preserves the `"First Work"` window title, `START`/`stop` default-button toggling, and original status strings while adding live `2-6-8` / `1-8-6` sequence pill indicators, live telemetry counters, Reset & Clear Log controls, and a color-coded scrollable timestamped event log.
- **Headless CLI mode**: Pass `--headless` (with optional `--count N`) to run without initializing wxWidgets/GTK—ideal for SSH sessions, logging, or scripted verification. 
  An example of headless use: wxfirstwork --start --headless > /tmp/wxfirstwork.log & will run in the background started and without user
  inteface and writing into the logfile. The tail -f /tmp/wxfirstwork.log terminal command will let you watch the logging
  of the data, Control-c will terminate the tail command if woch to stop it.
     
## Build & Test

Requires an x86/x86-64 CPU with `RDRAND`, a C++23 compiler (GCC 14+ or Clang 18+), GNU Make, and wxWidgets (`wx-config`; tested with wxWidgets 3.4 on Linux/GTK3 and portable to Haiku OS).
- On Haiku beta 6, to make the program you need 2 development installs: pkgman install wxqt_devel and pkgman install libsdl_devel 
  The make will succeed with these preconditions met.
- Haiku boot has 2 options the /boot/home/config/settings/boot/UserBootScript let's you add a line like wxfirstwork --start & which runs it at reboot started.
   The other option is the /boot/home/config/settings/boot/launch will start it but you have to select the start for it

```bash
make            # build ./wxfirstwork (override WX_CONFIG=... if needed)
make test       # build and run headless ./wxfirstwork_test
make sanitize   # build and run tests with ASan + UBSan
make hpkg       # build Haiku OS package build/wxfirstwork-<ver>-<rev>-<arch>.hpkg
make hpkg-stage # stage Haiku package tree + .PackageInfo in build/hpkg (works on Linux too)
make install    # install wxfirstwork to $(PREFIX)/bin (default /usr/local/bin)
make doc        # install man page wxfirstwork.1 to $(PREFIX)/share/man/man1
make clean
```

### Haiku OS Packaging (`.hpkg`)

On Haiku OS R1/beta6 (with GCC and wxWidgets installed via `pkgman` — `wxqt_devel` + `libsdl_devel` is recommended on Haiku, or `wxgtk_devel`):

```bash
pkgman install wxqt_devel libsdl_devel
make hpkg
# Install system-wide or for the current user:
pkgman install build/wxfirstwork-2.0.0-1-x86_64.hpkg
# Or drop the .hpkg directly into ~/config/packages/
```

> **Haiku R1/beta6 note:** If installing a prebuilt `.hpkg` directly, run `pkgman install wxqt_devel libsdl_devel` first as a workaround for a known Haiku R1/beta6 `requires` resolution bug.
>
> **QEMU/KVM testing:** Pass `-enable-kvm -cpu host` so the host CPU's `RDRAND` instruction is exposed to the Haiku guest.

The package installs:
- `apps/wxfirstwork` (with native Haiku app signature/version resources from `haiku/wxfirstwork.rdef`)
- `bin/wxfirstwork` (symlink for Terminal / `--headless` use)
- `data/deskbar/menu/Applications/First Work` (Deskbar Applications menu entry)
- `data/licenses/wxfirstwork License` and `documentation/packages/wxfirstwork/LICENSE`
- `documentation/man/man1/wxfirstwork.1` and `documentation/packages/wxfirstwork/README.md`

You can override `PKG_REV`, `HPKG_ARCH`, `HPKG_PACKAGER`, `HPKG_VENDOR`, `HPKG_LICENSE`, `HPKG_WX_PKG` (`wxqt_devel` or `wxgtk_devel`), `HPKG_OUT`, `HPKG_EXTRA_REQUIRES`, or `HPKG_SKIP_AUTO_WX_REQUIRES=1` when calling `make hpkg`.

Read the manual page directly with `man -l wxfirstwork.1`.

## Usage

```bash
./wxfirstwork [--start]
./wxfirstwork --headless [--count N]
```

### GUI Shortcuts

| Key | Action |
|---|---|
| `Space` / `S` | Start or stop the detector |
| `R` | Reset detector back to Candlestick search (`2-6-8`) and clear counters/log |
| `C` | Clear event log only |
| `Esc` / `Q` | Stop cleanly and close |
