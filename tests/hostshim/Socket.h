// Host stand-in for Haiku's BSocket: a blocking TCP socket with a read
// timeout, what HttpClient.cpp uses.
#ifndef RIW_HOSTSHIM_SOCKET_H
#define RIW_HOSTSHIM_SOCKET_H

#include "NetworkAddress.h"

#include <sys/time.h>
#include <unistd.h>

class BSocket {
public:
	~BSocket()
	{
		if (fSocket >= 0)
			close(fSocket);
	}

	status_t Connect(const BNetworkAddress& address, bigtime_t timeout)
	{
		fSocket = socket(address.Family(), SOCK_STREAM, 0);
		if (fSocket < 0)
			return errno;
		SetTimeout(timeout);
		if (connect(fSocket, address.Address(), address.Length()) != 0)
			return errno;
		return B_OK;
	}

	void SetTimeout(bigtime_t timeout)
	{
		struct timeval tv;
		tv.tv_sec = timeout / 1000000;
		tv.tv_usec = timeout % 1000000;
		setsockopt(fSocket, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
		setsockopt(fSocket, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
	}

	ssize_t Read(void* buffer, size_t size)
	{
		ssize_t n = read(fSocket, buffer, size);
		return n < 0 ? -1 : n;
	}

	ssize_t Write(const void* buffer, size_t size)
	{
		ssize_t n = write(fSocket, buffer, size);
		return n < 0 ? -1 : n;
	}

	int Socket() const { return fSocket; }

private:
	int fSocket = -1;
};

#endif
