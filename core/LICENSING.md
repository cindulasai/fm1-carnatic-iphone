# FM1 Carnatic licensing and provenance

FM1 Carnatic is free software under the GNU General Public License, version 3 only
(`GPL-3.0-only`, full text in `LICENSE`). It is a fork of [NACHTFAHRT](https://github.com/FartyPants/fm1-nachtfahrt),
itself a fork of [DUB-1](https://github.com/sbegueria/fm1-dub), a fork of
[AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (GPL-3.0-only), which is built on
Felucca's platform layer (through X0X and FoMni), and keeps their licence. FM1 Carnatic is based on FM1 Dark (itself after AISLING) and keeps its platform layer; the Carnatic engine and interface replaced that line's music engine (`amb.c`), which is no longer in this tree. If you distribute it, give your recipients its complete corresponding source under the same licence and retain the notices below.

## Where the code comes from

| What | Origin | Licence |
| --- | --- | --- |
| Platform: `firmware/hal/`, `firmware/loader/`, `firmware/src/{libc,lcd,gfx,usb,storage,ota,midi_uart}.c`, `tools/` (build, package, install, rescue), `web/fm1*.js` | [Felucca](https://github.com/hugelton/Felucca), Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments, as changed for [X0X](https://github.com/charlesvestal/fm1-x0x) and FoMni, then AMB-1, DUB-1, NACHTFAHRT and AISLING | GPL-3.0-only |
| `firmware/src/app/{panel,plat_fm1,main_fm1}.c` | adapted from X0X (itself from Felucca's `panel.c`, `main.c`, `audio.c`) | GPL-3.0-only |
| The Carnatic engine and interface: `firmware/src/dsp/{cm,composer,raga,tala,voices}.[ch]`, `firmware/src/app/cui.c`, `host/cm_host.c`, the Carnatic tests (`tests/host/{raga,tala,voices,composer,composer_tala,keys,vary,prayoga,korvai,tani,drone,skeleton}_test.c`, `tests/scenarios/`, `tests/{audio_probe,emu_test,demo_test}.py`), `tools/make_demos.*`, `docs/` | original project work by cindulasai: raga and tala tables, phrases, sollu and mohara patterns written from standard theory; the instrument models are textbook methods (Karplus-Strong, bowed waveguide, a Householder delay network) with the Aisling adaptations listed below | GPL-3.0-only |
| Fifth characters in `firmware/src/dsp/voices.c` | Adapted from [AISLING, amb.c at 5a4d20b](https://github.com/stephencummins/fm1-aisling/blob/5a4d20bb07059532c0ce2d10fbfde3bdf3fb8f63/firmware/src/dsp/amb.c), Copyright (C) 2026 Stephen Cummins. Fiddle, Chanter, Flute, Voice and Slide draw on `render_lead`. The Voice vowel data follows Felucca's VOICE, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments. Harp uses the pluck position from `KS_POS` with our existing string implementation. | GPL-3.0-only |
| The remaining files in `firmware/src/app` and `firmware/src/dsp/fastmath.h`, and the platform tests | AMB-1, as changed for DUB-1, then NACHTFAHRT, then AISLING (Copyright (C) 2026 Stephen Cummins for its changes), then FM1 Dark | GPL-3.0-only |

## Third-party material

| What | Licence | Where |
| --- | --- | --- |
| Barlow Semi Condensed (The Barlow Project Authors), the UI face | SIL OFL 1.1 | `assets/fonts/BarlowSemiCondensed-*.ttf`, `assets/fonts/Barlow-OFL.txt` |
| Terminus (Dimitar Toshkov Zhekov), an alternative font set | SIL OFL 1.1 | `assets/fonts/ter-u*.bdf`, `assets/fonts/Terminus-LICENSE.txt` |
| Uncial Antiqua (Astigmatic), a display face kept from the base | SIL OFL 1.1 | `assets/fonts/UncialAntiqua-Regular.ttf`, `assets/fonts/UncialAntiqua-OFL.txt` |
| JieLi AC79 SDK: `uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin` are read from your SDK checkout at build time and placed in the package; no SDK files are in this tree | Apache-2.0 | <https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK> |
| The emulator's screen reader on the site: `words.js` and `tts.js` from [fm1-reader](https://github.com/charlesvestal/fm1-reader) (Copyright (c) 2026 Charles Vestal) | MIT | `emu/reader/` on the site, with fm1-reader's `LICENSE`; not in this tree: `tools/get_reader.sh` fetches the commit `web/emu/reader.pin` names, and `web/emu/build.sh` checks each file against the pin's sums |
| The emulator's voice on the site: [eSpeak NG](https://github.com/espeak-ng/espeak-ng), English only, compiled to WebAssembly, with fm1-reader's `tts_worker.js`, its wrapper `tts_wrap.c` and its build script | GPL-3.0-or-later | `emu/reader/tts_worker.js` and `emu/reader/espeak/` on the site, with eSpeak NG's licence; `emu/reader/SOURCE.txt` names the commits of both sources. Fetched and checked as above |


## Trademarks

"Felucca" and "Hügelton Instruments" are names of Hügelton Instruments.
"M-VAVE" and "FM-1" are trademarks of their respective owners. FM1 Carnatic is independent firmware; it is
not affiliated with, endorsed by or supported by any of them.

## Radio

The inherited FM-1 platform code does not enable the Bluetooth / Wi-Fi radio of the hardware.

## FM1 Carnatic additions

The eight raga spaces and short phrase seeds are original project material by cindulasai. Carnatic theory references informed the design; no composition, sample bank or recording is included. FM1 Carnatic reuses the upstream engine and platform code identified in the table above, with its notices intact.

The inherited FM1 Dark DSP modules and their notices remain in this source tree. No LIRA-8 code, sample or sound bank is included. The source tree's Niagara Drift adaptation remains subject to its retained GPL-3.0-only notice; the Carnatic recipes keep the drive amount at zero.

The mridangam's stroke numbers were measured from the [Mridangam Stroke Dataset 1.5](https://zenodo.org/records/4068196) by Akshay Anantapadmanabhan, CC BY 3.0; no recording from it is included.
