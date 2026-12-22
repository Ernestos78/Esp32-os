#pragma once
/* host syntax-check stub: reuse the POSIX sockets from the host libc */
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#ifndef IPPROTO_UDP
#define IPPROTO_UDP 17
#endif
