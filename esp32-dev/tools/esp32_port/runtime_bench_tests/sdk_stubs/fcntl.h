#pragma once
#if defined(GAGGIA_HOST_POSIX_VFS)
#include_next <fcntl.h>
#else
#define F_SETFL 4
#define O_NONBLOCK 2048
int fcntl(int,int,...);

#endif
