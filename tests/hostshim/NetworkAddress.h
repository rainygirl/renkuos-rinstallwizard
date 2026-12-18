// Host stand-in for Haiku's BNetworkAddress: what HttpClient.cpp uses.
#ifndef RIW_HOSTSHIM_NETWORK_ADDRESS_H
#define RIW_HOSTSHIM_NETWORK_ADDRESS_H

#include "SupportDefs.h"

#include <netdb.h>
#include <stdio.h>
#include <string.h>

class BNetworkAddress {
public:
	status_t SetTo(const char* host, uint16 port)
	{
		return SetTo(AF_UNSPEC, host, port);
	}

	status_t SetTo(int family, const char* host, uint16 port)
	{
		struct addrinfo hints;
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = family;
		hints.ai_socktype = SOCK_STREAM;
		struct addrinfo* result = NULL;
		char service[8];
		snprintf(service, sizeof(service), "%u", (unsigned)port);
		if (getaddrinfo(host, service, &hints, &result) != 0 || result == NULL)
			return B_ERROR;
		memcpy(&fAddress, result->ai_addr, result->ai_addrlen);
		fLength = result->ai_addrlen;
		freeaddrinfo(result);
		return B_OK;
	}

	int Family() const { return fAddress.ss_family; }
	const sockaddr* Address() const { return (const sockaddr*)&fAddress; }
	socklen_t Length() const { return fLength; }

private:
	sockaddr_storage fAddress = {};
	socklen_t fLength = 0;
};

#endif
