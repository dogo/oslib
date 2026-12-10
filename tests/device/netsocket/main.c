// oslNetSocket* over TCP against server.py (run.py starts it in headless mode): connect, send
// and receive (also 64 KB, several packets), select with and without data waiting, the peer
// closing, connecting to a port nobody listens on or to a malformed address, and accepting a
// connection the server makes back.
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <oslib/oslib.h>

PSP_MODULE_INFO("netsocket", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define SERVER "127.0.0.1"
#define PORT 8123
#define BACK_PORT 8124  // where the server connects back to us
#define DEAD_PORT 8125  // nobody listens here

static FILE *f;
static unsigned char big[64 * 1024], back[64 * 1024];

static void check(const char *what, int ok) {
	fprintf(f, "%-44s %s\n", what, ok ? "PASS" : "FAIL");
	fflush(f);
}

// Receive exactly n bytes; returns how many came before the peer closed or an error
static int receiveAll(int s, void *buf, int n) {
	int got = 0;
	while (got < n) {
		int r = oslNetSocketReceive(s, (char *)buf + got, n - got);
		if (r <= 0)
			break;
		got += r;
	}
	return got;
}

static int sendAll(int s, const void *buf, int n) {
	int sent = 0;
	while (sent < n) {
		int r = oslNetSocketSend(s, (const char *)buf + sent, n - sent);
		if (r <= 0)
			break;
		sent += r;
	}
	return sent;
}

static int open(const char *mode) {
	int s = oslNetSocketCreate();
	if (s < 0 || !oslNetSocketConnect(s, SERVER, PORT) || sendAll(s, mode, 4) != 4) {
		if (s >= 0) oslNetSocketClose(s);
		return -1;
	}
	return s;
}

static void echo(void) {
	int s = open("ECHO");
	check("connect", s >= 0);
	if (s < 0) return;
	char buf[16] = "";
	check("send 5 bytes", oslNetSocketSend(s, "hello", 5) == 5);
	check("receive them back", receiveAll(s, buf, 5) == 5 && memcmp(buf, "hello", 5) == 0);

	for (int i = 0; i < (int)sizeof(big); i++)
		big[i] = (i * 7) & 255;
	check("send 64 KB", sendAll(s, big, sizeof(big)) == sizeof(big));
	check("receive 64 KB back, same bytes", receiveAll(s, back, sizeof(back)) == sizeof(back) && memcmp(big, back, sizeof(big)) == 0);

	fd_set set;
	oslNetSocketSetClear(&set);
	oslNetSocketSetAdd(s, &set);
	check("set has the socket", oslNetSocketSetIsMember(s, &set));
	int idle = oslNetSocketSetSelect(s + 1, &set);
	check("select, nothing waiting -> 0", idle == 0 && !oslNetSocketSetIsMember(s, &set));
	oslNetSocketSend(s, "x", 1);
	int ready = 0;
	for (int i = 0; i < 2000 && !ready; i++) {
		oslNetSocketSetClear(&set);
		oslNetSocketSetAdd(s, &set);
		ready = oslNetSocketSetSelect(s + 1, &set);
	}
	check("select, echo waiting -> 1, socket in set", ready == 1 && oslNetSocketSetIsMember(s, &set));
	check("...and it reads", receiveAll(s, buf, 1) == 1 && buf[0] == 'x');
	oslNetSocketSetRemove(s, &set);
	check("removed from the set", !oslNetSocketSetIsMember(s, &set));
	check("select beyond FD_SETSIZE -> -1", oslNetSocketSetSelect(FD_SETSIZE + 1, &set) == -1);
	oslNetSocketClose(s);
}

static void peerCloses(void) {
	int s = open("QUIT");
	char buf[4];
	check("peer closes: receive -> 0", s >= 0 && oslNetSocketReceive(s, buf, sizeof(buf)) == 0);
	if (s >= 0) oslNetSocketClose(s);
}

static void badConnects(void) {
	int s = oslNetSocketCreate();
	check("connect to a port nobody listens on -> 0", s >= 0 && !oslNetSocketConnect(s, SERVER, DEAD_PORT));
	if (s >= 0) oslNetSocketClose(s);
	s = oslNetSocketCreate();
	check("connect to a malformed address -> 0", s >= 0 && !oslNetSocketConnect(s, "not.an.ip", PORT));
	check("connect to NULL -> 0", s >= 0 && !oslNetSocketConnect(s, NULL, PORT));
	if (s >= 0) oslNetSocketClose(s);
}

static void acceptBack(void) {
	int l = oslNetSocketCreate();
	check("bind", l >= 0 && oslNetSocketBind(l, BACK_PORT));
	check("listen", l >= 0 && oslNetSocketListen(l, 1));
	int s = open("DIAL");
	char line[16];
	int n = snprintf(line, sizeof(line), "%d\n", BACK_PORT);
	if (s >= 0) sendAll(s, line, n);
	int c = l >= 0 ? oslNetSocketAccept(l) : -1;
	char buf[32] = "";
	check("accept the server's connection", c >= 0);
	check("receive from it", c >= 0 && receiveAll(c, buf, 14) == 14 && memcmp(buf, "hi from server", 14) == 0);
	check("server saw it delivered", s >= 0 && receiveAll(s, buf, 2) == 2 && memcmp(buf, "OK", 2) == 0);
	if (c >= 0) oslNetSocketClose(c);
	if (s >= 0) oslNetSocketClose(s);
	if (l >= 0) oslNetSocketClose(l);
}

int main() {
	oslInit(0);
	f = fopen("result.txt", "w");
	int r = oslNetInit();
	if (!r) r = oslConnectToAP(1, 30, NULL);
	if (r) {
		fprintf(f, "network %d FAIL\n", r);
	} else {
		echo();
		peerCloses();
		badConnects();
		acceptBack();
		oslNetTerm();
	}
	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
