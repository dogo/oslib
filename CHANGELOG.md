## Version 1.7.1

Added: Device tests run in PPSSPP 2.0 headless (run.py --headless), including tests for several PSPs at once, scripted buttons and networking<br>
Added: On-device tests for ad hoc pairing, rejection, leaving and filtering, message box, message dialog, OSK, keys, sockets and save data<br>
Fixed: Ad hoc: a connection request from a PSP not seen yet was dropped; it now adds the PSP, and its later hello fills in its nickname<br>
Fixed: oslNetSocketSetSelect left every socket in the set when none was ready<br>
Updated: The HTTP test runs with the device tests in PPSSPP headless instead of the PPSSPP Flatpak<br>

## Version 1.7.0

Added: intraFontSJIS is built into libosl.a<br>
Added: Host tests for ad hoc, network, USB, dialogs, keys, text, VFPU, images, PNG, GIF and intraFont SJIS; on-device tests for the VFPU and ad hoc init<br>
Fixed: VFPU instruction encodings, and oslSin/oslCos/oslVfpu_sinf/oslVfpu_cosf sharing one global buffer between threads<br>
Fixed: Audio races between channels, teardown and the power callback (use-after-free on standby); a playSound hook can cancel channel startup<br>
Fixed: WAV, BGM, MP3 (ID3/EA3 tags) and AT3 parsing and decoding of malformed files; MOD leaking on delete<br>
Fixed: Image allocation size overflow, PNG offsets and palette length, JPEG cache-line rounding and error handling, SFont PNG loader, PNG writer<br>
Fixed: GIF loader hardened; giflib updated to 6.1.3+ and trimmed to the decoder<br>
Fixed: Text boxes overflowing, splitting words and indexing with signed chars; console scroll<br>
Fixed: Depth test state, freeing VRAM images, VRAM manager bounds and address wraparound<br>
Fixed: VirtualFile open/close, line reader and removal of files from the list<br>
Fixed: Save/load, message, network config, browser and OSK dialogs: busy dialogs, out-of-memory and snapshot handling<br>
Fixed: Ad hoc: modules now loaded through sceUtilityLoadNetModule, peer table races, bounded wait for the group, init rolled back on failure<br>
Fixed: Network: module load errors, oslGetNetConfigs skipping the last profile, socket helpers, FD_SETSIZE in select<br>
Fixed: USB storage modules and drivers kept consistent when starting or stopping fails<br>
Updated: OSL_KEYLIST and OSL_REMOTEKEYLIST bit fields are unsigned: a pressed key reads 1, not -1<br>
Updated: oslDeinitUsbStorage returns an error code; oslConnectToAP returns OSL_USER_ABORTED when it stops without connecting<br>
Updated: libintraFont submodule to 128fe24<br>

## Version 1.6.0

Added: oslAudioSetSoundFilename, to remember a streamed sound's file by absolute path (custom stream drivers can use it)<br>
Added: Host tests for audio threads, BGM, VRAM manager and HTTP downloads; PPSSPP test for HTTP; more on-device tests<br>
Fixed: oslStopSound/oslDeleteSound returning while the audio thread still used the sound (use-after-free)<br>
Fixed: endCallbacks that delete, loop, replay or stop sounds hanging, deadlocking or freeing sounds in use<br>
Fixed: An endCallback playing another sound on its own or another busy voice hanging or deadlocking<br>
Fixed: oslPauseSound and standby undoing a pending stop (oslStopSound waited forever); paused streams resuming after standby<br>
Fixed: Streams after standby: file leaked, swapped under a running callback, reopened at the wrong position or not at all (relative paths)<br>
Fixed: ATRAC3 blocks and the MP3 sync scan read past their buffers; WAV and BGM load errors closing invalid files<br>
Fixed: BGM leaking its ADPCM state and crashing on formats other than IMA-ADPCM<br>
Fixed: PNGs with more palette entries than the pixel format holds, losing tRNS/colour key; greyscale JPEGs; CMYK JPEGs rejected<br>
Fixed: GIF and PNG loader leaks, failed conversions crashing, oslMoveImageTo and VRAM region shrink corrupting state<br>
Fixed: oslConvertColorEx ignoring the palette; RGB565 blue expanded from the wrong bits<br>
Fixed: oslScaleImage alpha, width-only scaling and indexed images (now read through the palette)<br>
Fixed: Tile maps whose tile count per line isn't a power of 2, and tilesets narrower than a tile crashing<br>
Fixed: SFont and formatted text macros writing past their buffers<br>
Fixed: Save/load and OSK dialogs leaking memory, and freeing another keyboard on failure<br>
Fixed: oslNetGetFile replacing files with partial downloads or directories; oslNetPostForm shutting HTTP down<br>
Fixed: oslNetPostForm's reply not terminated and cut to one packet<br>
Fixed: CMake builds without _PSP_FW_VERSION and with -O3; samples packaged over each other<br>
Updated: OSL_SOUND.filename holds 256 bytes (layout change: rebuild against the new headers)<br>
Updated: A new image's buffer starts zeroed, padding included<br>

## Version 1.5.7

Added: On-device tests for the key bit layout and the VRAM mode without the manager<br>
Fixed: Remote Hold switch (rmhold) read from the wrong bit, so it never turned on<br>
Fixed: VRAM images NULL when the VRAM manager is off (osl_useVramManager = 0)<br>
Fixed: VRAM palettes freed with their size in bits instead of bytes<br>
Fixed: 43 drawing.h entries shown in the docs as a raw code block<br>
Fixed: Doc errors in OSL_VOLUME_MAX, the Neoflash splash screen, oslSini/oslCosi and pixel access<br>
Updated: Docs list the key bits of OSL_KEYLIST and OSL_REMOTEKEYLIST on their own page<br>

## Version 1.5.6

Added: On-device test for the mirror queries and oslDeleteImage(NULL)<br>
Fixed: oslImageIsMirroredH/V returning the opposite of what oslMirrorImageH/V did<br>
Fixed: oslDeleteImage(NULL) crashing instead of doing nothing<br>
Fixed: 161 struct member and enum descriptions missing from the docs<br>
Fixed: Doc errors in oslWriteImageFile, oslLoadImageFileJPG, oslLoadFontFile, osl_autoSwizzleImages, OSL_MF_U16_GBA and others<br>

## Version 1.5.5

Added: On-device tests for sound loading by extension and oslDrawImageBig's 1024 px width limit<br>
Fixed: oslLoadSoundFile refusing MP3 and AT3 files and upper-case extensions<br>
Fixed: Docs claiming MP3/AT3 need kernel mode and crash without oslInitAudioME (they return NULL)<br>
Fixed: oslDrawImageBig marked deprecated though it is the only way to draw images over 512 px<br>
Fixed: oslUncacheImageData missing from the docs (its comment was on osl_curTexture)<br>
Updated: Sprite sheet and map tileset docs explain the 512x512 limit (GE wraps past texel 511)<br>

## Version 1.5.4

Added: On-device tests run over USB with PSPLink (image loaders, pixel formats, MP3/AT3 decoding)<br>
Fixed: Grey PNGs losing their alpha and having black pixels keyed out<br>
Fixed: Grey PNGs crashing and tRNS ignored when loaded into paletted formats<br>
Fixed: Image pixels set through the uncached pointer lost to stale cache lines<br>
Fixed: ATRAC3plus RIFF files without Sony's fmt extension refused<br>
Fixed: oslAdhocRequestConnection timing out at once<br>
Fixed: oslAdhocReceiveData overwriting the peer's MAC and returning the wrong size<br>
Fixed: remotePsp pointers naming another PSP after one leaves<br>
Fixed: Remote PSP list writing and reading past its array<br>
Fixed: Partial oslAdhocInit not undone on failure<br>
Fixed: Adhoc reading more bytes than a joining PSP sends<br>
Fixed: Adhoc product ID truncated (now the full 9 characters)<br>
Updated: Docs on image size, JPEG quality and WAV sources/sample rates corrected<br>
Updated: libosl.a is no longer tracked in git<br>

## Version 1.5.3

Added: Host unit test for the MP3/AT3 Media Engine code, run in CI<br>
Fixed: 44.1 kHz MP3 files playing as noise or silence (regression in 1.4.0)<br>
Fixed: Heap corruption and memory leak when playing, stopping or deleting AT3 sounds<br>
Fixed: Use-after-free of the codec buffer when deleting MP3 and AT3 sounds<br>
Fixed: MP3 frame buffer not 64-byte aligned for the Media Engine<br>
Fixed: MP3 parser feeding non-layer-III frame syncs to the decoder<br>
Fixed: Rotated draws of mirrored images looping forever<br>
Fixed: Mirrored images drawn out of place on the rotated draw path<br>

## Version 1.5.2

Added: Host unit tests (vram_mgr, VirtualFile) and on-device regression tests, run in CI<br>
Added: cppcheck as a real CI gate<br>
Fixed: Stale GE texture cache after render-to-texture, CPU/DMA writes or drawing >512 px images by slice<br>
Fixed: Unscaled images blurred with the bilinear filter on (fractional UVs are still filtered)<br>
Fixed: oslSini/oslCosi tables truncated instead of rounded (oslSini(30, 100) returned 49)<br>
Fixed: Diagonal jag and shifted sampling in strip-blitted images (>64 px) when scaled<br>
Fixed: oslScaleImageCreate() failure not propagated<br>
Fixed: Defects reported by cppcheck<br>
Fixed: Makefile now tracks header dependencies<br>
Updated: Code formatting enforced with uncrustify; LF line endings<br>

## Version 1.5.1

Added: MP3 support in the audio sample<br>
Added: CMake and Makefile presets for sample projects<br>
Added: Build instructions and LSP support details in README<br>
Fixed: GIF line buffer overflow and crash on load failure<br>
Fixed: PNG palette buffer overflow<br>
Fixed: VRAM allocation bugs and alignment<br>
Fixed: Memory VFS EOF check and virtual file list removal<br>
Fixed: ATRAC header validation before reading its fields<br>
Fixed: Signed overflow in RGB and RGBA macros<br>
Fixed: Handling of larger BGM buffers<br>
Fixed: Savedata key copy warning<br>
Fixed: CMake runtime output directory and target name consistency<br>

## Version 1.5.0

Added: Audio BGM sample and jump sound effect in the audio sample<br>
Added: Auto-generated osl_config.h; OSL_IMAGE_* flags no longer needed in samples<br>
Added: Mode field to VIRTUAL_FILE struct for open mode tracking<br>
Added: CMake sample builds in CI<br>
Fixed: WAV streaming length calculation for mono and stereo<br>
Fixed: BGM streaming playback<br>
Fixed: Prefer PSP SDK for image/zlib libraries, falling back to bundled loaders when missing<br>
Fixed: PSP toolchain now loaded before the project() declaration<br>
Fixed: memset usage and connection message formatting in adhoc<br>
Fixed: Volatile qualifiers to prevent longjmp clobber warnings in PNG<br>
Fixed: Sign-compare and missing prototype warnings<br>
Fixed: Doxyfile warnings<br>
Updated: giflib, libintraFont and libpspmath are now submodules<br>
Updated: macOS CI image to 15 (was 13) and more systems in the build matrix<br>
Updated: Third-party library warnings suppressed in the build system<br>
Updated: Uncrustify configuration and code formatting<br>

## Version 1.4.0

Added: Automated releases and CI/CD pipeline improvements<br>
Added: Static analysis tools (cppcheck and uncrustify)<br>
Added: CMake modern configuration with improved installation paths<br>
Added: DrawMap sample<br>
Fixed: Memory safety improvements and buffer overflow prevention<br>
Fixed: Enhanced audio system with better codec handling and ADPCM decoding<br>
Fixed: Refactored Save/Load dialog, OSK, VirtualFile, and input handling<br>
Fixed: Improved shape drawing, message box, and UI rendering<br>
Fixed: Better documentation and code structure across multiple modules<br>
Fixed: PNG loading and SFont handling with improved memory management<br>
Updated: Uncrustify code formatting<br>
Updated: Enhanced shapes sample with C++ support and fixed texturing<br>

## Version 1.3.0

Added: Comprehensive documentation for all modules (Audio, Browser, Dialog, Keys, Map, Net, OSK, Text, SFont, SaveLoad, VFPU, USB, VirtualFile, vram_mgr, and more)<br>
Added: Doxygen documentation generation in CI/CD pipeline<br>
Updated: Doxygen to 1.12.0 (from 1.8.7)<br>
Updated: CODE_OF_CONDUCT.md and issue templates<br>
Fixed: Refactored and improved image manipulation functions (oslDrawImage, oslDrawImageBig, oslMoveImageTo, oslScaleImageCreate, oslSetImagePixel, oslResetImageProperties)<br>
Fixed: Enhanced swizzle/unswizzle functions for better performance<br>
Fixed: Improved oslGetImagePixel and oslSetDrawBuffer functions<br>
Fixed: Better image conversion and palette search functions<br>
Fixed: Refactored oslLoadImageFile and oslWriteImageFile for better safety<br>
Fixed: Improved oslLoadImageFileJPG and GIF loading code<br>
Fixed: Enhanced drawing functions with better documentation and code formatting<br>
Fixed: Removed old references to modv2 and dead files<br>

## Version 1.2.0

Updated: intraFont to latest version with bug fixes, performance improvements, and new features<br>
Fixed: Improved oslLoadImageFilePNG code formatting, removed unused code, simplified error handling, and optimized palette handling<br>
Fixed: Enhanced text functions with better font type support, improved rendering, optimized resource management, detailed comments and improved code readability<br>

## Version 1.1.3

Updated: libpng to 1.6<br>
Fixed: Make oslib build with newer PSP toolchain<br>
Fixed: Multiple definitions of...'<br>

## Version 1.1.2

Updated: libpng to 1.5<br>
Updated: Doxyfile to 1.8.6<br>
Fixed: Doxygen warnings<br>

## Version 1.1.1a

Added: Some Strangelove fixes<br>
Updated: zlib 1.2.5<br>
Fixed: oslLoadImageFilePNG.c<br>

## Version 1.1.1

Added: Net functions (from PGE LUA)<br>
Added: oslDrawStringLimited (limit a string blit to a fixed width)<br>
Fixed: Loading an intraFont using Virtual fileSystem<br>
Fixed: Bugs by STAS (many thanks)<br>

## Version 1.1.0

Added: VFPU Math Library libpspmath version 4 by MrMr[iCE]<br>
Added: Remote control functions<br>
Added: Sony Browser (see the sample)<br>
Added: oslDrawStringf [oslDrawStringf(0, 0, "Test string %i", 1);]<br>
Added: Adhoc functions (based on pspZorba's adhoc sample)<br>
Added: Switched to libjpeg to load jpg<br>
Added: Switched to intraFont 0.31<br>
Added: Functions to delete a savedata or save without multi list (thanks to valantin)<br>
Fixed: Debug console<br>
Fixed: Minor bugs<br>

## Version 1.0.1

Added: Support for UTF-8 with intraFont (many thanks to nextos!!!)<br>
Fixed: Corrupted graphic using intraFont<br>
Fixed: MP3/ATRAC3+ playback under kernel 3.xx (sorry, I didn't test it before)<br>
Fixed: Crash in MP3 playback after some seconds (many thanks to Drakon for reporting and testing)<br>
Fixed: Message boxes work now<br>

## Version 1.0.0

Added: oslSetReadKeysFunction<br>
Added: All USB.c functions now works<br>
Added: OSL_VERSION<br>
Added: oslSetHoldForAnalog<br>
Added: Support for intraFont.<br>
Added: Dialogs (message, error and net conf)<br>
Added: On Screen Keyboard<br>
Added: Save and load<br>
Fixed: Tagged MP3 and ATRAC3+ now works<br>
Fixed: osl_keys->analogToDPadSensivity now works correctly<br>
