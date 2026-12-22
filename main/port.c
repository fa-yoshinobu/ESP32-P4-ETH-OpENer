#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "lwip/sockets.h"
#include "esp_timer.h"
#include "networkhandler.h"
#include "opener_error.h"
#include "opener_api.h"

MilliSeconds GetMilliSeconds(void) { return esp_timer_get_time() / 1000; }
EipStatus NetworkHandlerInitializePlatform(void) { return kEipStatusOk; }
void ShutdownSocketPlatform(int fd) { shutdown(fd, SHUT_RDWR); }
void CloseSocketPlatform(int fd) { close(fd); }
int SetSocketToNonBlocking(int fd) { return fcntl(fd, F_SETFL, O_NONBLOCK); }

int SetQosOnSocket(int fd, CipUsint dscp) {
    int tos = dscp << 2;
    return setsockopt(fd, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
}

int GetSocketErrorNumber(void) { return errno; }
char *GetErrorMessage(int code) { return strerror(code); }
void FreeErrorMessage(char *message) { (void)message; }
void *CipCalloc(size_t count, size_t size) { return calloc(count, size); }
void CipFree(void *ptr) { free(ptr); }
