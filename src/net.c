#include <pspkernel.h>
#include <pspsdk.h>
#include <pspwlan.h>
#include <psputility.h>
#include <psputility_netmodules.h>
#include <pspwlan.h>
#include <pspnet.h>
#include <pspnet_inet.h>
// #include <pspnet_apctl.h>		//<-- STAS: included in net.h
#include <pspnet_resolver.h>
#include <psphttp.h>
#include <pspssl.h>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <limits.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>

#include "oslib.h"
#include "net.h"

static int networkIsActive = 0;                 // <-- STAS: network initialization flag

static const int netModules[6] = {
	PSP_NET_MODULE_COMMON,
	PSP_NET_MODULE_INET,
	PSP_NET_MODULE_PARSEURI,
	PSP_NET_MODULE_PARSEHTTP,
	PSP_NET_MODULE_HTTP,
	PSP_NET_MODULE_SSL
};

static void oslCopyNetField(char *dst, size_t dstSize, const char *src, size_t srcSize) {
	if (!dst || dstSize == 0)
		return;
	if (!src || srcSize == 0) {
		dst[0] = '\0';
		return;
	}
	size_t maxLen = dstSize - 1;
	if (srcSize < maxLen)
		maxLen = srcSize;
	size_t len = 0;
	while (len < maxLen && src[len] != '\0') {
		len++;
	}
	memcpy(dst, src, len);
	dst[len] = '\0';
}

int oslLoadNetModules() {
	for (int i = 0; i < 6; i++) {
		int res = sceUtilityLoadNetModule(netModules[i]);
		if (res < 0) {
			for (int j = i - 1; j >= 0; j--) {
				sceUtilityUnloadNetModule(netModules[j]);
			}
			return res;
		}
	}
	return 0;
}

int oslUnloadNetModules() {
	for (int i = 5; i >= 0; i--) {
		sceUtilityUnloadNetModule(netModules[i]);
	}
	return 0;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// Public API
///////////////////////////////////////////////////////////////////////////////////////////////////
int oslIsWlanPowerOn() {
	return sceWlanDevIsPowerOn();
}

int oslIsWlanConnected() {
	union SceNetApctlInfo apctlInfo;

	if (sceNetApctlGetInfo(PSP_NET_APCTL_INFO_IP, &apctlInfo) == 0)
		return 1;
	else
		return 0;
}

int oslGetNetConfigs(struct oslNetConfig *result) {
	if (!result)
		return 0;

	int index = 0;
	netData name, ip;

	for (index = 1; index <= OSL_MAX_NET_CONFIGS; index++) {
		if (sceUtilityCheckNetParam(index))
			break;

		memset(&name, 0, sizeof(name));
		memset(&ip, 0, sizeof(ip));

		if (sceUtilityGetNetParam(index, PSP_NETPARAM_NAME, &name) == 0)
			oslCopyNetField(result[index - 1].name, sizeof(result[index - 1].name), name.asString, sizeof(name.asString));
		else
			result[index - 1].name[0] = '\0';

		if (sceUtilityGetNetParam(index, PSP_NETPARAM_IP, &ip) == 0)
			oslCopyNetField(result[index - 1].IP, sizeof(result[index - 1].IP), ip.asString, sizeof(ip.asString));
		else
			result[index - 1].IP[0] = '\0';
	}
	return index - 1;
}

// <-- STAS: intelligent NetTerm routine which takes care of exact oslNetInit step.
//			Note: PSP sometime reboots when we try to deinitialize things not initialized yet.
int oslNetTermEx(int step) {
	switch (step) {
	case 0:
		sceHttpSaveSystemCookie();
	case 7:
		sceHttpsEnd();
	case 6:
		sceHttpEnd();
	case 5:
		sceSslEnd();
	case 4:
		sceNetApctlTerm();
	case 3:
		sceNetResolverTerm();
	case 2:
		sceNetInetTerm();
	case 1:
		sceNetTerm();
	}
	oslUnloadNetModules();
	networkIsActive = 0;                    // <-- STAS: network is uninitialized marker
	return 0;
}

int oslIsNetActive() {
	return networkIsActive;
}

// <-- STAS END -->

int oslNetInit() {
	int res;

	if (networkIsActive)
		return 0;

	if (oslLoadNetModules() < 0)
		return OSL_NET_ERROR_NET;

	res = sceNetInit(128 * 1024, 42, 4 * 1024, 42, 4 * 1024);
	if (res < 0) {
		oslUnloadNetModules();
		return OSL_NET_ERROR_NET;
	}

	res = sceNetInetInit();
	if (res < 0) {
		oslNetTermEx(1);
		return OSL_NET_ERROR_INET;
	}

	res = sceNetResolverInit();
	if (res < 0) {
		oslNetTermEx(2);
		return OSL_NET_ERROR_RESOLVER;
	}

	res = sceNetApctlInit(0x10000, 48);
	if (res < 0) {
		oslNetTermEx(3);
		return OSL_NET_ERROR_APCTL;
	}

	res = sceSslInit(0x28000);
	if (res < 0) {
		oslNetTermEx(4);
		return OSL_NET_ERROR_SSL;
	}

	res = sceHttpInit(0x25800);
	if (res < 0) {
		oslNetTermEx(5);
		return OSL_NET_ERROR_HTTP;
	}

	res = sceHttpsInit(0, 0, 0, 0);
	if (res < 0) {
		oslNetTermEx(6);
		return OSL_NET_ERROR_HTTPS;
	}

	res = sceHttpsLoadDefaultCert(0, 0);
	if (res < 0) {
		oslNetTermEx(7);
		return OSL_NET_ERROR_CERT;
	}

	res = sceHttpLoadSystemCookie();
	if (res < 0) {
		oslNetTermEx(7);
		return OSL_NET_ERROR_COOKIE;
	}
	networkIsActive = 1;                    // <-- STAS: network is initialized marker
	return 0;
}

int oslNetTerm() {
	if (!networkIsActive)
		return 0;
	return oslNetTermEx(0);                 // <-- STAS: full deinitialization
}

int oslGetIPaddress(char *IPaddress) {
	if (!IPaddress)
		return OSL_ERR_APCTL_GETINFO;

	union SceNetApctlInfo apctlInfo;
	memset(&apctlInfo, 0, sizeof(apctlInfo));
	IPaddress[0] = '\0';

	if (sceNetApctlGetInfo(PSP_NET_APCTL_INFO_IP, &apctlInfo)) {
		return OSL_ERR_APCTL_GETINFO;
	}

	apctlInfo.ip[sizeof(apctlInfo.ip) - 1] = '\0';
	strcpy(IPaddress, apctlInfo.ip);
	return 0;
}

int oslConnectToAP(int config, int timeout,
                   int (*apctlCallback)(int state)) {
	int err = 0;
	int connected = 0;
	int stateLast = -1;

	if (!oslIsWlanPowerOn()) {
		return OSL_ERR_WLAN_OFF;
	}

	err = sceNetApctlConnect(config);
	if (err)
		return OSL_ERR_APCTL_CONNECT;

	time_t startTime;
	time_t currTime;
	time(&startTime);

	while (!osl_quit) {
		// Check timeout
		time(&currTime);
		if (currTime - startTime >= timeout) {
			if (apctlCallback != NULL)
				(*apctlCallback)(OSL_ERR_APCTL_TIMEOUT);
			oslDisconnectFromAP();
			err = OSL_ERR_APCTL_TIMEOUT;
			break;
		}

		int state;
		err = sceNetApctlGetState(&state);
		if (err) {
			if (apctlCallback != NULL)
				(*apctlCallback)(OSL_ERR_APCTL_GETSTATE);
			oslDisconnectFromAP();
			err = OSL_ERR_APCTL_GETSTATE;
			break;
		}

		if (state > stateLast) {
			stateLast = state;
			if (apctlCallback != NULL) {
				if ((*apctlCallback)(state)) {
					oslDisconnectFromAP();
					err = OSL_USER_ABORTED;
					break;
				}
			}
		}

		if (state == PSP_NET_APCTL_STATE_GOT_IP) {
			connected = 1;
			break; // connected with static IP
		}

		sceKernelDelayThread(50 * 1000);
	}

	if (!connected && err == 0) {
		oslDisconnectFromAP();
		err = OSL_USER_ABORTED;
	}

	return err;
}

int oslDisconnectFromAP() {
	sceNetApctlDisconnect();
	return 0;
}

int oslGetAPState() {
	int state;
	int err = sceNetApctlGetState(&state);
	if (err)
		return OSL_ERR_APCTL_GETSTATE;
	return state;
}

// The following functions are copied from PGE LUA source code:
// http://svn.luaplayer.org/pge/pgeNet.c
int oslResolveAddress(char *address, char *resolvedIP) {
	if (!address || !resolvedIP)
		return OSL_ERR_RESOLVER_RESOLVING;

	struct hostent *host = gethostbyname(address);
	if (!host || !host->h_addr_list || host->h_length != (int)sizeof(struct in_addr))
		return OSL_ERR_RESOLVER_RESOLVING;

	// Use memcpy via uintptr_t: host gethostbyname() (e.g. macOS) may return an unaligned h_addr_list
	char *addrPtr = NULL;
	memcpy(&addrPtr, (const void *)(uintptr_t)host->h_addr_list, sizeof(addrPtr));
	if (!addrPtr)
		return OSL_ERR_RESOLVER_RESOLVING;

	struct in_addr addr;
	memcpy(&addr, (const void *)(uintptr_t)addrPtr, sizeof(addr));
	const char *ip = inet_ntoa(addr);
	if (!ip)
		return OSL_ERR_RESOLVER_RESOLVING;

	strcpy(resolvedIP, ip);
	return 0;
}

// Finishes a replacement that oslNetGetFile didn't complete (e.g. a power-off between its
// renames): without <file>, <file>.oslbak is the old file; with it, a leftover
static int oslNetRecoverBackup(const char *filepath, const char *bakpath) {
	SceIoStat st;
	int hadFile = sceIoGetstat(filepath, &st) >= 0;
	if (hadFile && FIO_S_ISDIR(st.st_mode))
		return -1;
	if (sceIoGetstat(bakpath, &st) < 0)
		return 0;
	if (FIO_S_ISDIR(st.st_mode))
		return -1;
	return hadFile ? sceIoRemove(bakpath) : sceIoRename(bakpath, filepath);
}

int oslNetGetFile(const char *url, const char *filepath) {
	if (!url || !filepath)
		return OSL_ERR_HTTP_GENERIC;

	int template, connection = -1, request = -1, ret, status;
	int result = OSL_ERR_HTTP_GENERIC, opened = 0;
	SceUID fd = -1;
	SceULong64 length, written = 0;
	unsigned char readbuffer[8192];
	char tmppath[PATH_MAX], bakpath[PATH_MAX];

	// The download goes to <filepath>.oslpart (names reserved to OSLib, see net.h): an existing
	// file is replaced only by a complete one
	if (snprintf(tmppath, sizeof(tmppath), "%s.oslpart", filepath) >= (int)sizeof(tmppath) ||
	    snprintf(bakpath, sizeof(bakpath), "%s.oslbak", filepath) >= (int)sizeof(bakpath))
		return OSL_ERR_HTTP_GENERIC;

	if (oslNetRecoverBackup(filepath, bakpath) < 0)
		return OSL_ERR_HTTP_GENERIC;

	template = sceHttpCreateTemplate("OSL-agent/0.0.1 libhttp/1.0.0", 1, 1);
	if (template < 0)
		return OSL_ERR_HTTP_TEMPLATE;

	result = OSL_ERR_HTTP_TIMEOUT;
	if (sceHttpSetResolveTimeOut(template, 3000000) < 0 ||
	    sceHttpSetRecvTimeOut(template, 60000000) < 0 ||
	    sceHttpSetSendTimeOut(template, 60000000) < 0)
		goto end;

	result = OSL_ERR_HTTP_CONNECT;
	connection = sceHttpCreateConnectionWithURL(template, url, 0);
	if (connection < 0)
		goto end;

	result = OSL_ERR_HTTP_REQUEST;
	request = sceHttpCreateRequestWithURL(connection, PSP_HTTP_METHOD_GET, (char *)url, 0);
	if (request < 0 || sceHttpSendRequest(request, 0, 0) < 0)
		goto end;

	// Anything but 200 OK is not the file
	result = OSL_ERR_HTTP_GENERIC;
	if (sceHttpGetStatusCode(request, &status) < 0 || status != 200)
		goto end;

	fd = sceIoOpen(tmppath, PSP_O_WRONLY | PSP_O_TRUNC | PSP_O_CREAT, 0777);
	if (fd < 0)
		goto end;
	opened = 1;
	while ((ret = sceHttpReadData(request, readbuffer, sizeof(readbuffer))) > 0) {
		if (sceIoWrite(fd, readbuffer, ret) != ret)
			goto end;
		written += ret;
	}
	if (ret < 0)
		goto end; // read error: the cleanup closes the file
	ret = sceIoClose(fd);
	fd = -1;
	if (ret < 0)
		goto end;

	// A connection that closes early just ends the data: check it against the length, if sent
	if (sceHttpGetContentLength(request, &length) >= 0 && length != written)
		goto end;

	// FAT can't rename over a file: move the old one aside, and back if the new one can't go in
	int hadFile = sceIoRename(filepath, bakpath) >= 0;
	if (sceIoRename(tmppath, filepath) < 0) {
		if (hadFile) sceIoRename(bakpath, filepath);
		goto end;
	}
	if (hadFile) sceIoRemove(bakpath);
	result = 0;

end:
	if (fd >= 0) sceIoClose(fd);
	if (result && opened) sceIoRemove(tmppath); // only what this call wrote
	if (request >= 0) sceHttpDeleteRequest(request);
	if (connection >= 0) sceHttpDeleteConnection(connection);
	sceHttpDeleteTemplate(template);
	//	sceHttpEnd();						//<-- STAS: This should be done in oslNetTerm() only !

	return result;
}

int oslNetPostForm(const char *url, char *data, char *response, unsigned int responsesize) {
	int template, connection, request, ret, status;

	// The reply is always a string: empty until it has been read in full
	if (response != NULL && responsesize > 0)
		response[0] = '\0';

	if (!url)
		return OSL_ERR_HTTP_CONNECT;

	size_t dataLen = data ? strlen(data) : 0;

	/*										//<-- STAS: HTTP library was already initialized (see oslNetInit()) !
	        ret = sceHttpInit(20000);
	        if(ret < 0)
	                return OSL_ERR_HTTP_INIT;
	 */// <-- STAS END -->
	template = sceHttpCreateTemplate("OSL-agent/0.0.1 libhttp/1.0.0", 1, 1);
	if (template < 0) {
		return OSL_ERR_HTTP_TEMPLATE;
	}

	ret = sceHttpSetResolveTimeOut(template, 3000000);
	if (ret < 0) {
		sceHttpDeleteTemplate(template);
		return OSL_ERR_HTTP_TIMEOUT;
	}

	ret = sceHttpSetRecvTimeOut(template, 60000000);

	if (ret < 0) {
		sceHttpDeleteTemplate(template);
		return OSL_ERR_HTTP_TIMEOUT;
	}

	ret = sceHttpSetSendTimeOut(template, 60000000);

	if (ret < 0) {
		sceHttpDeleteTemplate(template);
		return OSL_ERR_HTTP_TIMEOUT;
	}

	connection = sceHttpCreateConnectionWithURL(template, url, 0);

	if (connection < 0) {
		sceHttpDeleteTemplate(template);
		return OSL_ERR_HTTP_TIMEOUT;
	}

	sceHttpEnableKeepAlive(connection);
	request = sceHttpCreateRequestWithURL(connection, PSP_HTTP_METHOD_POST, (char *)url, dataLen);
	if (request < 0) {
		sceHttpDeleteConnection(connection);
		sceHttpDeleteTemplate(template);
		return OSL_ERR_HTTP_REQUEST;
	}

	sceHttpAddExtraHeader(request, "Content-Type", "application/x-www-form-urlencoded", 0);

	ret = sceHttpSendRequest(request, data, (unsigned int)dataLen);
	if (ret < 0) {
		sceHttpDeleteRequest(request);
		sceHttpDeleteConnection(connection);
		sceHttpDeleteTemplate(template);
		return OSL_ERR_HTTP_REQUEST;
	}

	ret = sceHttpGetStatusCode(request, &status);
	if (ret < 0) {
		sceHttpDeleteRequest(request);
		sceHttpDeleteConnection(connection);
		sceHttpDeleteTemplate(template);
		return OSL_ERR_HTTP_GENERIC;
	}

	if (status != 200) {
		sceHttpDeleteRequest(request);
		sceHttpDeleteConnection(connection);
		sceHttpDeleteTemplate(template);
		return OSL_ERR_HTTP_GENERIC;
	}

	if (response != NULL && responsesize > 0) {
		// A read returns what has arrived: read until the end or the buffer is full, then terminate
		unsigned int length = 0;
		while (length < responsesize - 1) {
			ret = sceHttpReadData(request, response + length, responsesize - 1 - length);
			if (ret < 0) {
				response[0] = '\0';
				sceHttpDeleteRequest(request);
				sceHttpDeleteConnection(connection);
				sceHttpDeleteTemplate(template);
				return OSL_ERR_HTTP_GENERIC;
			}
			if (ret == 0)
				break;
			length += ret;
		}
		response[length] = '\0';
	}

	sceHttpDeleteRequest(request);
	sceHttpDeleteConnection(connection);

	sceHttpDeleteTemplate(template);
	//	sceHttpEnd();						//<-- STAS: This should be done in oslNetTerm() only !

	return 1;
}

int oslNetSocketCreate(void) {
	int sock;

	sock = socket(PF_INET, SOCK_STREAM, 0);

	if (sock < 0)
		return -1;

	return sock;
}

int oslNetSocketAccept(int socket) {
	int sock;

	struct sockaddr_in client;

	socklen_t size = sizeof(client);

	sock = accept(socket, (struct sockaddr *)&client, &size);

	if (sock < 0)
		return -1;

	return sock;
}

int oslNetSocketBind(int socket, unsigned short port) {
	struct sockaddr_in addr;

	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	addr.sin_addr.s_addr = htonl(INADDR_ANY);

	int error;

	error = bind(socket, (struct sockaddr *)&addr, sizeof(addr));

	if (error < 0)
		return 0;

	return 1;
}

int oslNetSocketListen(int socket, unsigned int maxconn) {
	int error;

	error = listen(socket, maxconn);

	if (error < 0)
		return 0;

	return 1;
}

int oslNetSocketConnect(int socket, char *ip, unsigned short port) {
	if (!ip)
		return 0;

	struct sockaddr_in addr;

	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	if (inet_aton(ip, &(addr.sin_addr)) == 0)
		return 0;

	if (connect(socket, (struct sockaddr *)&addr, sizeof(addr)) < 0)
		return 0;

	return 1;
}

int oslNetSocketSend(int socket, const void *data, int length) {
	int bytessent = send(socket, data, length, 0);

	return bytessent;
}

int oslNetSocketReceive(int socket, void *data, int length) {
	int bytesrecv = recv(socket, data, length, 0);

	return bytesrecv;
}

void oslNetSocketClose(int socket) {
	close(socket);
}

void oslNetSocketSetClear(fd_set *set) {
	if (!set)
		return;
	FD_ZERO(set);
}

void oslNetSocketSetAdd(int socket, fd_set *set) {
	if (!set || socket < 0 || socket >= FD_SETSIZE)
		return;
	FD_SET(socket, set);
}

void oslNetSocketSetRemove(int socket, fd_set *set) {
	if (!set || socket < 0 || socket >= FD_SETSIZE)
		return;
	FD_CLR(socket, set);
}

int oslNetSocketSetIsMember(int socket, fd_set *set) {
	if (!set || socket < 0 || socket >= FD_SETSIZE)
		return 0;
	if (FD_ISSET(socket, set))
		return 1;

	return 0;
}

int oslNetSocketSetSelect(unsigned int maxsockets, fd_set *set) {
	if (!set || maxsockets > (unsigned int)FD_SETSIZE)
		return -1;

	// TODO: Add argument manipulation of timeout etc.
	int numsockets;
	struct timeval tv;

	tv.tv_sec = 0;
	tv.tv_usec = 1000;

	numsockets = select((int)maxsockets, set, NULL, NULL, &tv);

	if (numsockets < 0)
		return -1;
	// select may leave the set as it was when nothing is ready: say none is
	if (numsockets == 0)
		FD_ZERO(set);

	return numsockets;
}
