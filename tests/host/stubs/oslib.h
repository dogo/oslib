/*
 * Host-side stand-in for src/oslib.h: just enough for the pure-logic sources
 * under test to compile without the PSP SDK. Real headers are reused where
 * they are SDK-free.
 */
#ifndef _OSLIB_H_
#define _OSLIB_H_

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

#define oslMin(x, y) (((x) < (y)) ? (x) : (y))
#define oslMax(x, y) (((x) > (y)) ? (x) : (y))

#include "pspsdk.h"
#include "drawing.h"
#include "VirtualFile.h"
#include "vram_mgr.h"
#include "audio.h"
#include "bgm.h"
#include "text.h"

#ifdef OSL_TEST_DIALOGS
#include <psputility.h>
#include "browser.h"
#include "osk.h"
#include "dialog.h"
void oslDrawSaveLoad(void);
int oslGetLoadSaveStatus(void);
int oslSyncFrameEx(int frameskip, int max_frameskip, int vsync);
void oslEndFrame(void);
#endif

void oslHandleLoadNoFailError(const char *filename);
extern int osl_quit;
#ifdef OSL_TEST_MESSAGEBOX
#include "keys.h"
#include "messagebox.h"
void oslWaitVSync(void);
void oslQuit(void);
#else
void oslDebug(const char *format, ...);
void oslFatalError(const char *format, ...);
#endif
extern int (*osl_powerCallback)(int, int, void *);

#ifdef OSL_TEST_NET_WRAP
#include <sys/select.h>
#include <sys/socket.h>
int osl_test_accept(int sock, struct sockaddr *addr, socklen_t *len);
int osl_test_connect(int sock, const struct sockaddr *addr, socklen_t len);
int osl_test_select(int nfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds, struct timeval *timeout);
#define accept osl_test_accept
#define connect osl_test_connect
#define select osl_test_select
#endif

#endif
