#include "Resume.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace resume {

namespace {

std::string
Trim(const std::string& text)
{
	size_t start = text.find_first_not_of(" \t\r\n");
	if (start == std::string::npos)
		return std::string();
	size_t end = text.find_last_not_of(" \t\r\n");
	return text.substr(start, end - start + 1);
}


// A non-negative decimal number filling all of text; -1 otherwise.
long long
Number(const std::string& text)
{
	if (text.empty() || text.size() > 18)
		return -1;
	for (size_t i = 0; i < text.size(); i++) {
		if (!isdigit((unsigned char)text[i]))
			return -1;
	}
	return atoll(text.c_str());
}

} // namespace


ContentRange
ParseContentRange(const std::string& rawValue)
{
	ContentRange range;
	std::string value = Trim(rawValue);
	if (value.size() < 6 || strncasecmp(value.c_str(), "bytes", 5) != 0
		|| (value[5] != ' ' && value[5] != '\t'))
		return range;
	value = Trim(value.substr(6));
	size_t slash = value.find('/');
	if (slash == std::string::npos)
		return range;
	std::string span = Trim(value.substr(0, slash));
	std::string total = Trim(value.substr(slash + 1));
	if (total == "*")
		range.total = -1;
	else if ((range.total = Number(total)) < 0)
		return range;

	if (span == "*") {
		// Only an unsatisfied range has no span, and it always has a size.
		range.valid = range.total >= 0;
		return range;
	}
	size_t dash = span.find('-');
	if (dash == std::string::npos)
		return range;
	range.first = Number(Trim(span.substr(0, dash)));
	range.last = Number(Trim(span.substr(dash + 1)));
	range.valid = range.first >= 0 && range.last >= range.first
		&& (range.total < 0 || range.last < range.total);
	if (!range.valid)
		range.first = range.last = -1;
	return range;
}


Action
Decide(int status, const std::string& contentRange,
	const std::string& contentLength, long long have, long long& knownTotal)
{
	if (status == 206) {
		ContentRange range = ParseContentRange(contentRange);
		if (!range.valid || range.first != have)
			return kStartOver;
		if (range.total >= 0) {
			// Another size than before: the file changed on the server.
			if (knownTotal >= 0 && range.total != knownTotal)
				return kStartOver;
			knownTotal = range.total;
		}
		return kAppend;
	}
	if (status >= 200 && status < 300) {
		// The whole file, also when a range was asked for: the server
		// cannot send pieces, or the file is not the one we have the start
		// of (If-Range did not match).
		long long length = Number(Trim(contentLength));
		knownTotal = length;
		return kFromStart;
	}
	if (status == 416 && have > 0) {
		ContentRange range = ParseContentRange(contentRange);
		if (range.valid && range.total == have
			&& (knownTotal < 0 || knownTotal == have)) {
			knownTotal = have;
			return kComplete;
		}
		return kStartOver;
	}
	return kHttpError;
}


std::string
Validator(const std::string& rawEtag, const std::string& rawLastModified)
{
	std::string etag = Trim(rawEtag);
	if (etag.size() >= 2 && etag[0] == '"' && etag[etag.size() - 1] == '"')
		return etag;
	// A weak (W/"...") or malformed ETag: the date, if there is one.
	return Trim(rawLastModified);
}


int
RangeSupport(const std::string& rawValue)
{
	std::string value = Trim(rawValue);
	if (value.empty())
		return 0;
	if (strcasecmp(value.c_str(), "none") == 0)
		return -1;
	// "bytes", possibly among other units.
	for (size_t pos = 0; pos < value.size();) {
		size_t comma = value.find(',', pos);
		if (comma == std::string::npos)
			comma = value.size();
		if (strcasecmp(Trim(value.substr(pos, comma - pos)).c_str(),
				"bytes") == 0)
			return 1;
		pos = comma + 1;
	}
	return -1;
}


int
RetryDelay(int attempt)
{
	static const int kDelays[kAutomaticTries] = { 3, 10, 30 };
	if (attempt < 1 || attempt > kAutomaticTries)
		return 0;
	return kDelays[attempt - 1];
}

} // namespace resume
