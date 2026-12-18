#ifndef RIW_HTTP_CLIENT_H
#define RIW_HTTP_CLIENT_H

#include <sys/types.h>

#include <functional>
#include <string>
#include <vector>

// HTTP/1.1 GET over a plain socket or OpenSSL. Haiku's own Network Kit has
// no TLS on some builds (the arm64 image, the gcc2 x86 libs), so https is
// spoken here directly; the server certificate is checked against Haiku's CA
// bundle and the host name.
namespace Http {

// Called with each piece of the body; return false to stop the transfer.
typedef std::function<bool(const char* data, size_t size)> SinkFunc;
// done/total in bytes; total is -1 when the server did not say.
typedef std::function<void(off_t done, off_t total)> ProgressFunc;

// Follows redirects. Returns false on a transport error (error says why).
// A completed request with any status returns true; status holds it.
bool Get(const std::string& url, const std::vector<std::string>& headers,
	const SinkFunc& sink, const ProgressFunc& progress, int& status,
	std::string& error);

// The whole body into a string, for small API responses.
bool GetString(const std::string& url,
	const std::vector<std::string>& headers, std::string& body, int& status,
	std::string& error);

// Why a request failed before an HTTP answer came.
enum Failure {
	kFailNone,
	kFailName,			// the host name did not resolve
	kFailUnreachable,	// no route to the host
	kFailRefused,
	kFailTimeout,		// no connection or no answer in time
	kFailCertificate,	// the server's certificate is not trusted
	kFailSecure,		// the TLS handshake failed otherwise
	kFailCutOff,		// the connection broke off or went silent
	kFailProtocol		// not HTTP, too many redirects
};

// The failures that come and go with the network, worth trying again.
bool IsNetworkFailure(Failure failure);

// A HEAD request with its own timeout (microseconds) for connecting and for
// each read, following redirects. True when an HTTP answer came: status, and
// the Content-Length in length (-1 when not given). False with failure and
// error set otherwise.
bool Head(const std::string& url, long long timeout, int& status,
	long long& length, Failure& failure, std::string& error);

// A download into a file that can go on where it stopped: Fetch() again
// with the same Download asks for the rest (a Range request, with If-Range
// so that a changed file is sent whole), and starts again from the
// beginning when the server cannot send the rest.
struct Download {
	std::string url;
	std::string path;
	long long have = 0;			// bytes in the file
	long long total = -1;		// the whole size, once known
	std::string validator;		// ETag or Last-Modified, for If-Range
	int ranges = 0;				// the server sends pieces: 1 yes, -1 no, 0 ?
	bool started = false;		// the file is ours (written by Fetch)
	bool startedOver = false;	// bytes kept earlier had to be dropped
	Failure failure = kFailNone;	// why the last Fetch was interrupted
	// Called when a body starts arriving, with where it goes on (0: from
	// the beginning).
	std::function<void(long long from)> onStart;
};

enum FetchResult {
	kFetchDone,
	kFetchInterrupted,	// the network failed; the bytes so far are kept
	kFetchFailed		// anything else; the file is deleted
};

// progress gets the bytes in the file and the whole size (-1 if unknown).
FetchResult Fetch(Download& download, const ProgressFunc& progress,
	std::string& error);

} // namespace Http

#endif
