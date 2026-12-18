#ifndef RIW_RESUME_H
#define RIW_RESUME_H

#include <string>

// Going on with a download that broke off: what the server's answer to a
// Range request means, and how long to wait before trying again by itself.
// Plain functions of header values, so tests/resume_test.cpp runs them on a
// development host; HttpClient.cpp does the requests.

namespace resume {

// "bytes 100-199/1000" -> first 100, last 199, total 1000; "bytes */1000"
// (the answer to an unsatisfiable range) -> first -1, total 1000. A total
// of "*" is -1.
struct ContentRange {
	bool valid;
	long long first;
	long long last;
	long long total;

	ContentRange() : valid(false), first(-1), last(-1), total(-1) {}
};

ContentRange ParseContentRange(const std::string& value);

enum Action {
	kAppend,	// the body goes on at the end of the file
	kFromStart,	// the body is the whole file: write it over what is there
	kComplete,	// the file is already whole
	kStartOver,	// the answer cannot be used: ask again without a range
	kHttpError	// not a 2xx/416 answer
};

// The answer (status, Content-Range, Content-Length; empty when absent) to a
// request for the bytes from `have` on (have 0: no Range was sent). total is
// the file's size as known from an earlier answer (-1 if not known).
// knownTotal is set to the whole size when the answer tells it.
Action Decide(int status, const std::string& contentRange,
	const std::string& contentLength, long long have, long long& knownTotal);

// The If-Range value for a later request: a strong ETag, else the
// Last-Modified date; empty when neither can be used (a weak ETag never
// matches in If-Range, so the server would always send the whole file).
std::string Validator(const std::string& etag,
	const std::string& lastModified);

// What Accept-Ranges says: 1 "bytes", -1 "none", 0 not said.
int RangeSupport(const std::string& acceptRanges);

// The number of tries made by themselves, one after another without a
// byte gained, before the user is asked.
const int kAutomaticTries = 3;

// Seconds to wait before automatic try number `attempt` (1 ..
// kAutomaticTries); 0 when the user should be asked instead.
int RetryDelay(int attempt);

} // namespace resume

#endif
