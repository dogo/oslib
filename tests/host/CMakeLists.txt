# Host-side unit tests for the parts of OSLib that don't need PSP hardware.
# Standalone project: the root CMakeLists.txt forces the PSP toolchain.
#
#   cmake -S tests/host -B build-host-tests && cmake --build build-host-tests && ctest --test-dir build-host-tests
cmake_minimum_required(VERSION 3.13)
project(OSLibHostTests C)

set(CMAKE_C_STANDARD 11)
set(OSL_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)

set(OSL_HOST_SANITIZER "address,undefined" CACHE STRING "Compiler sanitizers for host tests")

enable_testing()

# Sources are compiled from a copy: a quoted #include "oslib.h" always resolves
# next to the including file first, which would pick src/oslib.h over the stub.
function(osl_host_test name)
	set(copies)
	foreach(src ${ARGN})
		get_filename_component(base ${src} NAME)
		configure_file(${OSL_SRC}/${src} ${CMAKE_CURRENT_BINARY_DIR}/osl_src/${base} COPYONLY)
		list(APPEND copies ${CMAKE_CURRENT_BINARY_DIR}/osl_src/${base})
	endforeach()
	add_executable(${name} ${name}.c ${copies})
	# stubs/ first so its oslib.h shadows the real (PSP-only) one
	target_include_directories(${name} PRIVATE stubs ${CMAKE_CURRENT_SOURCE_DIR} ${OSL_SRC})
	# VRAM addresses are 32-bit integers stored in pointers, as on the PSP
	target_compile_options(${name} PRIVATE -Wall -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast
		-fsanitize=${OSL_HOST_SANITIZER} -fno-sanitize-recover=all -fno-omit-frame-pointer)
	target_link_options(${name} PRIVATE -fsanitize=${OSL_HOST_SANITIZER})
	add_test(NAME ${name} COMMAND ${name})
endfunction()

osl_host_test(test_vram_mgr vram_mgr.c)
osl_host_test(test_virtualfile vfile/VirtualFile.c vfile/vfsFile.c)
osl_host_test(test_media audio/media.c vfile/VirtualFile.c vfile/vfsFile.c)
osl_host_test(test_mod audio/mod.c)
target_link_libraries(test_mod PRIVATE pthread)
osl_host_test(test_adhoc adhoc/pspadhoc.c)
target_include_directories(test_adhoc PRIVATE ${OSL_SRC}/adhoc)
target_link_libraries(test_adhoc PRIVATE pthread)
osl_host_test(test_net net.c)
target_compile_definitions(test_net PRIVATE OSL_TEST_NET_WRAP)
osl_host_test(test_audio audio/audio.c vfile/VirtualFile.c vfile/vfsFile.c)
target_link_libraries(test_audio PRIVATE pthread)
# PSP: build the standby (power callback) code too; calloc: let the test fail allocations
target_compile_definitions(test_audio PRIVATE PSP calloc=osl_test_calloc)
osl_host_test(test_bgm audio/bgm.c vfile/VirtualFile.c vfile/vfsFile.c)
osl_host_test(test_text text.c vfile/VirtualFile.c vfile/vfsFile.c)
osl_host_test(test_usb usb.c)
osl_host_test(test_keys keys.c messagebox.c)
target_compile_definitions(test_keys PRIVATE OSL_TEST_MESSAGEBOX)

osl_host_test(test_dialogs browser.c osk.c dialog.c)
target_compile_definitions(test_dialogs PRIVATE OSL_TEST_DIALOGS malloc=osl_test_malloc free=osl_test_free)
osl_host_test(test_vfpu vfpu.c)
target_link_libraries(test_vfpu PRIVATE m)

osl_host_test(test_image_core
	image.c
	palette.c
	image/oslSwizzleImage.c
	image/oslUnswizzleImage.c
	image/oslScaleImage.c
	image/oslConvertImageTo.c
	image/oslDrawImageBig.c
	oslib.c
	oslHandleLoadNoFailError.c
)
target_compile_definitions(test_image_core PRIVATE OSL_TEST_IMAGE_CORE)
target_link_libraries(test_image_core PRIVATE m)

find_package(PNG QUIET)
if(PNG_FOUND)
	osl_host_test(test_png
		image/format/oslLoadImageFilePNG.c
		image.c
		palette.c
		image/oslConvertImageTo.c
		vfile/VirtualFile.c
		vfile/vfsFile.c
	)
	target_compile_definitions(test_png PRIVATE OSL_TEST_IMAGE_CORE)
	target_link_libraries(test_png PRIVATE PNG::PNG)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/giflib/dgif_lib.c")
	set(GIFLIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/giflib")
	set(GIFLIB_HOST_SRCS
		${GIFLIB_DIR}/dgif_lib.c
		${GIFLIB_DIR}/gif_err.c
		${GIFLIB_DIR}/gifalloc.c
		${GIFLIB_DIR}/openbsd-reallocarray.c
	)
	set_source_files_properties(${GIFLIB_HOST_SRCS} PROPERTIES COMPILE_OPTIONS "-w")
	osl_host_test(test_gif image/format/oslLoadImageFileGIF.c vfile/VirtualFile.c vfile/vfsFile.c)
	target_sources(test_gif PRIVATE ${GIFLIB_HOST_SRCS})
	target_include_directories(test_gif PRIVATE ${GIFLIB_DIR})
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/libintraFont/src/intraFontSJIS.c")
	set(INTRAFONT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/libintraFont")
	set(INTRAFONT_SJIS_SRC "${INTRAFONT_DIR}/src/intraFontSJIS.c")
	set_source_files_properties(${INTRAFONT_SJIS_SRC} PROPERTIES COMPILE_OPTIONS "-w")
	add_executable(test_intrafont_sjis test_intrafont_sjis.c ${INTRAFONT_SJIS_SRC})
	target_include_directories(test_intrafont_sjis SYSTEM PRIVATE ${INTRAFONT_DIR}/include)
	target_compile_options(test_intrafont_sjis PRIVATE -Wall
		-fsanitize=${OSL_HOST_SANITIZER} -fno-sanitize-recover=all -fno-omit-frame-pointer)
	target_link_options(test_intrafont_sjis PRIVATE -fsanitize=${OSL_HOST_SANITIZER})
	add_test(NAME test_intrafont_sjis COMMAND test_intrafont_sjis)
endif()
