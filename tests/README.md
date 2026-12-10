# Tests

## CMake sample builds

The build CI job compiles every sample standalone, then builds the audio sample in
`samples/audio/build/debug` and all samples together in `samples/cbuild`. It checks
that every sample has its own EBOOT, that the audio sample's `Resources/music.bgm`
is copied byte for byte, and that standalone and nested build trees are not copied
into the sample outputs as assets. It also checks that `rectAndFonts` produces its
own executable name and that the shapes sample's C++ source is not copied as an asset.

## Host unit tests (`tests/host`)

Pure-logic parts of OSLib (VRAM allocator, memory virtual files, ...) compiled
for the host with AddressSanitizer/UBSan. `stubs/oslib.h` replaces the PSP-only
header; add a source to a test with `osl_host_test()` in `CMakeLists.txt`.

```sh
cmake -S tests/host -B build-host-tests
cmake --build build-host-tests
ctest --test-dir build-host-tests --output-on-failure
```

Runs in CI on every push.

`test_audio` also checks custom-driver cancellation and deletion of another channel's sound
from an end callback, using pthread conditions to hold the decoder until the test releases it.
It also checks end callbacks that play another sound: on their own voice (with another buffer
size), on each other's voice at the same time, and while the main thread deletes the new sound,
replaces it or stops the old one; pausing or entering standby while a stop is pending (the stop
wins), a stream paused across standby (stays paused, its file is reopened), a stop while
oslAudioVSync reopens a file, and a stream played after a standby (its file reopened, the closed
one freed, played from its start) or replayed while a callback the standby interrupted still
reads it (the file only changes between two callbacks); streams remember their file as an
absolute path, reopened after a chdir elsewhere (a virtual file's name, or a path over 255
characters once absolute, as given); and a reopened file whose channel ended while it opened
being closed, from oslAudioVSync and from oslPlaySound (a file source counts opens and closes); and a thread that can't allocate its buffer (calloc failures are
injected), which can't be checked on the PSP: there a malloc after one failed on a full heap
can crash or hang in the libc. `test_bgm` checks that truncated BGM headers and formats other
than IMA-ADPCM are rejected, and that deleting a BGM frees all it allocated.

## Device tests (`tests/device`)

Behaviour that only real hardware shows (GE, VFPU, ...). PPSSPP before 2.0 is not a
substitute: e.g. 1.20.4 does not model the GE texture cache, even with the
software renderer. PPSSPP 2.0 headless matches the PSP's output on most of them (see below).

Each test runs once without UI, writes `result.txt` with a `PASS`/`FAIL` line
per case next to itself (visual tests also save the frame they drew as
`screen.png`) and exits. Tests link the installed `libosl.a`, so `make install`
first.

**Over USB (no screen needed):** start [PSPLink](https://github.com/pspdev/psplinkusb/releases)
on the PSP with the cable plugged in (not in USB mode), then

```sh
tests/device/run.py            # all tests; or e.g. tests/device/run.py seams
```

builds each test, runs it on the PSP and prints its results; they land in
`tests/device/<test>/` on the PC. A test also fails if its `result.txt` or
`screen.png` differs from the `expected.txt`/`expected.png` recorded on a real
PSP (the PSP gives byte-identical output run to run), which catches changes the
PASS thresholds let through. After an intended change, re-record them with
`tests/device/run.py --update <test>`. A test that times out is reported with the
last `usbhostfs_pc`/`pspsh` lines and, if it crashed, PSPLink's exception
record; PSPLink is then reset. Only one `usbhostfs_pc` may run: a second one
can grab the PSP when PSPLink reconnects after a test. `--port` changes the `usbhostfs_pc`/`pspsh`
port (default 10000). The approach comes from
[pspautotests](https://github.com/hrydgard/pspautotests).

**In PPSSPP (no PSP):** with `PPSSPPHeadless` from PPSSPP 2.0 or later (the Linux AppImage
ships it; `--appimage-extract` it),

```sh
tests/device/run.py --headless /path/to/PPSSPPHeadless   # all tests, or name some
```

runs each test in the emulator with `host0:` at `tests/device`, WLAN and its ad hoc server on.
Outputs are compared with the PSP's `expected.txt`/`expected.png`, except where the emulator is
known to differ: there `expected.headless.txt`/`.png` holds its output, and is compared with instead
(it may contain `FAIL` lines for PSP behaviour the emulator doesn't model). PPSSPP 2.0 differs on
`at3`/`mp3` (decoded PCM checksums), `bigdraw` (draws the 1100 px image right) and `soundload` (loads
MP3/AT3 before `oslInitAudioME`). `--headless --update` records these files only where the output
differs from the PSP's. The hardware stays the reference: record `expected.txt`/`.png` on a PSP.

A test whose directory has an `instances` file runs on that many PSPs at once. In headless mode
`run.py` starts that many emulator instances the way PPSSPP's `Tools/adhoc_multi.py` does (instance
1 runs the ad hoc server, all at PSP speed and kept in step in emulated time, on fresh ports); each
PSP writes `result-<role>.txt`, and these are compared as one `result.txt`. A `headless.args` file
adds emulator options, e.g. `--press SECONDS:MASK,...` to hold buttons at given emulated times. A
`server.py` is started for the test's run and answers it on `127.0.0.1:8123`. Over PSPLink, which
drives one PSP, presses no buttons and has no Wi-Fi profile here, tests with any of these files are
skipped.

**From the memory stick:**

```sh
make -C tests/device/texcache
cp tests/device/texcache/EBOOT.PBP /path/to/memstick/PSP/GAME/texcache/
# run it on the PSP, then read PSP/GAME/texcache/result.txt
```

CI only checks that they build.

| Test | Covers |
|---|---|
| `texcache` | Re-drawing an image after render-to-texture or a CPU write (including a >512px image drawn by slice) samples the new contents, not stale texture-cache lines |
| `bilinear` | With the bilinear filter on, a 1:1 image matches its source pixel for pixel (mirrored too), while a stretched image is still filtered |
| `seams` | Images split into pieces (strip blit >64 px, `oslDrawImageBig` >512 px, map tiles) show no gaps, bleeding or per-strip sampling differences |
| `pixelcache` | Pixels set with `oslSetImagePixel` (written uncached) survive `oslUncacheImage` when the image reuses a block its previous owner left as dirty cache lines, and when the next heap block is written through the cache; RAM image data starts on a cache line |
| `formats` | An image converted to 5650/5551/4444/8-bit palette and drawn 1:1 shows its colours as the GE widens them (bit replication), linear or swizzled |
| `blend` | Each `oslSetAlpha` effect (none, RGBA, alpha, add, sub, tint, with full and half coefficients) blends a solid image over the background as its formula says, within the GE's rounding |
| `rotate` | `oslDrawImage`'s rotated path (any angle, or a hotspot) draws a mirrored 100 px wide image in the same place as the plain one with its halves swapped, at 0/90/37 degrees, and finishes (it looped forever on widths not a multiple of 64) |
| `imgload` | PNG (RGBA/RGB/16-bit/interlaced/palette 8 and 4 bit/tRNS/grey variants), JPEG (baseline, progressive, greyscale) and GIF load into `OSL_PF_8888` with the pixels ImageMagick decodes from the same file (`gen.sh`), and grey PNGs key out the colour key like RGB ones |
| `imgpal` | PNGs loaded into `OSL_PF_8BIT`/`OSL_PF_4BIT` (palette with and without tRNS, grey 4/8/16-bit and grey+tRNS, and a 256-entry palette into 4 bit, with tRNS or a colour key too, which go through `oslConvertImageTo`) resolve through their palette to the pixels ImageMagick decodes. Injected image/palette allocation failures return NULL without leaking images; failed conversions preserve their source. `imgpal.prx N` runs only pixel case N |
| `textbounds` | An SFont with more than 256 letters is rejected (it wrote past `OSL_SFONT`), one with 10 loads all 10; `oslDrawStringf` and `oslPrintf` with 1500 characters return (built with `-fstack-protector-all`, an overflowed buffer ends the test) |
| `imgmem` | A failed `oslMoveImageTo` keeps the image where it was; repeated GIF (two frames, missing file, no VRAM after the 32-bit decode) and PNG (no VRAM for the image or for its conversion) loads keep no heap; `oslConvertImageTo` without memory for the palette returns NULL; a GIF with a 256-entry colour table loads into `OSL_PF_4BIT` with the right colours |
| `drawfix` | Tile maps (normal and GBA) whose tileset has 3 tiles per line draw each tile's colour, and one whose tileset is narrower than a tile draws nothing (it divided by zero); `oslScaleImageCreate` keeps a uniform image's alpha and colour, also when only the width changes, scales 8 and 4-bit images to 8888 through their palette, an 8-bit image to 8-bit with its indices and a copy of its palette, and refuses 8888 to 8-bit; an `OSL_PF_8BIT` image converts to 8888 through its palette |
| `dialogmem` | Autosaves free their copy of the data, including a completed save replaced without calling end; allocation and SDK initialization failures roll back all three save modes. A keyboard set up but never activated can be freed; reinitializing its data frees the old output only after allocation succeeds; `oslInitOsk`'s failures free only what they made, leaving another active keyboard alone. Heap measured with `mallinfo`; linker wrappers inject allocation and SDK failures. Writes, then removes, `ms0:/PSP/SAVEDATA/OSLTEST00MEMTEST`. The added reinitialization, failure, and replacement lines in `expected.txt` are expected results, not yet recorded on hardware |
| `wavload` | WAVs decode to the file's own samples, whole or streamed, from the memory stick or from memory (`ram:/`); 22050 Hz doubles each sample; 48 and 32 kHz files play at 404 and 303 Hz instead of 440 (no divider for those rates) |
| `bigdraw` | A 600 px wide image: `oslDrawImage` draws texels 512+ wrapped (column x shows x-512), `oslDrawImageBig` draws them right; `oslDrawImageBig` draws a 1024 px wide image right and a 1100 px one wrong (its documented width limit) |
| `imgmisc` | `oslImageIsMirroredH`/`V` report what `oslMirrorImageH`/`V` did (on a whole image and on a tile), `oslDeleteImage(NULL)` returns, and a new image's buffer (padding included) starts zeroed in RAM and VRAM |
| `keybits` | Each `OSL_KEYLIST` and `OSL_REMOTEKEYLIST` bit field reads the SDK's button bit (`PSP_CTRL_*`, `PSP_HPRM_*`) and no other field does; no buttons need pressing |
| `palvram` | With `osl_useVramManager = 0` (VRAM as a stack), a VRAM image gets allocated, and deleting a VRAM palette gives back exactly its bytes so the next image doesn't overlap a live one |
| `soundload` | Before `oslInitAudioME`, the MP3 and AT3 loaders return NULL (no crash, user mode); after it, `oslLoadSoundFile` hands `.wav`, `.bgm` (any case), `.mp3` and `.at3` to their loaders, streamed, and returns NULL for other extensions. Uses the sounds of the `wavload`, `mp3` and `at3` tests |
| `soundlife` | Missing WAV and BGM files load as NULL (no crash); `oslDeleteSound` returns only after the sound's audio thread is done with it; a channel whose thread can't be created (no stack memory) ends, and plays the next sound; stopping a sound while its callback runs ends it without its endCallback (a loop used to replay it, a self-deleting one to free it under the stop), two endCallbacks stopping each other's sound don't deadlock; an endCallback playing the next sound on its own voice (mono, 1152 samples) plays it, two playing on each other's voice at once don't deadlock; loading and deleting a BGM 20 times keeps no heap; pausing, resuming or toggling a sound whose stop an endCallback requested lets it end; a standby (its power callback) suspends a playing stream and leaves a paused one paused, and oslAudioVSync reopens both files and frees the closed ones; a stream played after the standby gets its file reopened without keeping the closed one; an endCallback replaying a stream after a standby reopens it from its audio thread, which has no current directory (the stream keeps an absolute path), also for a stream on ms0 in a directory whose absolute path exceeds 64 bytes, loaded by a relative name after a chdir there and replayed after a chdir back |
| `soundprio` | With the main thread above the audio threads, `oslPlaySound` on a channel whose thread is ending lets that thread finish (it used to spin forever). The test times its wake-up into the few-us end window |
| `mp3` | MP3 files decode frame by frame on the Media Engine with the right frame count, level, pitch and PCM: MPEG-1 44.1 kHz (with an ID3v2 tag) and 48 kHz, MPEG-2 22.05 kHz mono. Copy the `.mp3` files along with the EBOOT when running from the memory stick |
| `vfpu` | `oslVfpu_sinf`/`oslVfpu_cosf` (radians) and `oslSin`/`oslCos` (degrees), which run hand-encoded VFPU instructions, match libm times the distance within 1e-5 over negative, fractional and large angles and negative distances |
| `adhocpair` | Two PSPs (`instances`: 2, headless only for now): one sees the other and requests a connection, the other accepts it, also when the request arrives before any hello of the requester did, and a ping/pong goes through `oslAdhocSendData`/`oslAdhocReceiveData`; both terminate cleanly |
| `adhocreject` | Two PSPs: a rejected connection request comes back as `OSL_ADHOC_JOINED` on both sides, and asking again gets accepted |
| `adhocleave` | Two PSPs: when the connected peer leaves (`oslAdhocTerm`), the other sees it `OSL_ADHOC_DISCONNECTED`, the peer count drops to 0 and a new request to it fails at once |
| `adhocfilter` | Three PSPs: while B pings A over a connection, C (connected to nobody) sends datagrams to A; `oslAdhocReceiveData` for B returns only B's |
| `messagebox` | Buttons pressed by the emulator (`headless.args`): `oslMessageBox` returns the option of the button pressed, leaves the drawing state and draw buffer as it found them (also when opened while drawing), and a box without buttons closes with X; `screen.png` is the first box |
| `httpget` | Networking against `server.py`: `oslNetGetFile` downloads a file complete; a 404, a connection cut short or a missing directory returns an error and leaves an existing file (and no `.oslpart`); a failed `oslNetPostForm` doesn't shut HTTP down for the next call; its reply (20000 bytes, several packets) comes back as a string in full, cut to a small buffer, and empty after a 404 |
| `netsocket` | `oslNetSocket*` over TCP against `server.py`: connect, send and receive (also 64 KB in several packets), `oslNetSocketSetSelect` with nothing waiting (empty set) and with data waiting, the peer closing (receive returns 0), connecting to a port nobody listens on or to a malformed or `NULL` address, and bind/listen/accept of a connection the server makes back |
| `msgdialog` | The firmware's message dialogs with buttons pressed by the emulator: a yes/no dialog starts on No, so X answers No, Left then X answers Yes, and O backs out; a plain message and an error dialog close with O |
| `osk` | The firmware's on-screen keyboard with buttons pressed by the emulator: Start keeps the initial text, X types the selected key, O deletes the last character; `oslOskGetText` and `oslOskGetTextUCS2` return the same text |
| `keys` | Buttons pressed by the emulator at known times: `oslWaitKey` returns the key when it is pressed, two at once packed lower key first; a button held 1 s reads as held about 60 times, pressed once and released once, and with autorepeat 20/10 pressed again at reads 20, 30, 40 and 50 |
| `savedata` | Autosave then autoload returns the same bytes, a second autosave of another size replaces them, and autoloading a missing save fails (`0x80110307`); removes the save it wrote. Runs on a PSP too |
| `adhocinit` | `oslAdhocInit` loads the ad hoc modules, joins a group alone and starts matching; `oslAdhocTerm` undoes it, so a second init succeeds. Needs the WLAN switch on; no second PSP |
| `at3` | ATRAC3 at 132/105/66 kbps (block align 384/304/192, the last joint stereo) and ATRAC3plus, with and without Sony's fmt extension, decode frame by frame on the Media Engine with exactly data size / block align frames, the right level and pitch. `gen.sh` regenerates the files from a 440 Hz sine with [atracdenc](https://github.com/dcherednik/atracdenc). Copy the `.at3` files along with the EBOOT when running from the memory stick |
