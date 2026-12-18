// Host tests for src/Resume.cpp: what a server's answer to a Range request
// means, and the pauses between automatic tries. Run by
// tests/run-host-tests.sh.

#include "Resume.h"

#include <stdio.h>

#include <string>

using namespace resume;

static int sFailures = 0;
static int sChecks = 0;

#define CHECK(condition) \
	do { \
		sChecks++; \
		if (!(condition)) { \
			sFailures++; \
			fprintf(stderr, "%s:%d: FAILED: %s\n", __FILE__, __LINE__, #condition); \
		} \
	} while (0)


static void
TestContentRange()
{
	ContentRange r = ParseContentRange("bytes 100-199/1000");
	CHECK(r.valid && r.first == 100 && r.last == 199 && r.total == 1000);
	r = ParseContentRange("  BYTES 0-0/1 ");
	CHECK(r.valid && r.first == 0 && r.last == 0 && r.total == 1);
	r = ParseContentRange("bytes 5-9/*");
	CHECK(r.valid && r.first == 5 && r.last == 9 && r.total == -1);
	r = ParseContentRange("bytes */1000");
	CHECK(r.valid && r.first == -1 && r.total == 1000);
	CHECK(!ParseContentRange("bytes */*").valid);
	CHECK(!ParseContentRange("").valid);
	CHECK(!ParseContentRange("bytes").valid);
	CHECK(!ParseContentRange("items 0-9/10").valid);
	CHECK(!ParseContentRange("bytes=0-9/10").valid);
	CHECK(!ParseContentRange("bytes 9-0/10").valid);
	CHECK(!ParseContentRange("bytes 0-10/10").valid);	// past the end
	CHECK(!ParseContentRange("bytes -1-9/10").valid);
	CHECK(!ParseContentRange("bytes 0-9").valid);
	CHECK(!ParseContentRange("bytes 0-9/1x").valid);
	CHECK(!ParseContentRange("bytes 99999999999999999999-1/2").valid);
}


static void
TestDecide()
{
	long long total = -1;
	// First request, whole file.
	CHECK(Decide(200, "", "1000", 0, total) == kFromStart && total == 1000);
	total = -1;
	CHECK(Decide(200, "", "", 0, total) == kFromStart && total == -1);

	// The rest, as asked.
	total = 1000;
	CHECK(Decide(206, "bytes 400-999/1000", "600", 400, total) == kAppend
		&& total == 1000);
	total = -1;
	CHECK(Decide(206, "bytes 400-999/1000", "600", 400, total) == kAppend
		&& total == 1000);
	total = -1;
	CHECK(Decide(206, "bytes 400-999/*", "600", 400, total) == kAppend
		&& total == -1);

	// Another piece than asked for, or another size: start over.
	total = 1000;
	CHECK(Decide(206, "bytes 0-999/1000", "", 400, total) == kStartOver);
	CHECK(Decide(206, "bytes 500-999/1000", "", 400, total) == kStartOver);
	CHECK(Decide(206, "bytes 400-1199/1200", "", 400, total) == kStartOver);
	CHECK(Decide(206, "", "", 400, total) == kStartOver);
	CHECK(Decide(206, "garbage", "", 400, total) == kStartOver);

	// The server sent everything (no ranges, or If-Range did not match).
	total = 1000;
	CHECK(Decide(200, "", "1200", 400, total) == kFromStart && total == 1200);

	// Asked for bytes past the end: done if the sizes agree.
	total = 1000;
	CHECK(Decide(416, "bytes */1000", "", 1000, total) == kComplete);
	total = -1;
	CHECK(Decide(416, "bytes */1000", "", 1000, total) == kComplete
		&& total == 1000);
	total = 1000;
	CHECK(Decide(416, "bytes */900", "", 1000, total) == kStartOver);
	CHECK(Decide(416, "", "", 1000, total) == kStartOver);
	total = 1200;
	CHECK(Decide(416, "bytes */1000", "", 1000, total) == kStartOver);
	CHECK(Decide(416, "bytes */1000", "", 0, total) == kHttpError);

	CHECK(Decide(404, "", "", 0, total) == kHttpError);
	CHECK(Decide(404, "", "", 400, total) == kHttpError);
	CHECK(Decide(500, "", "", 400, total) == kHttpError);
	CHECK(Decide(304, "", "", 400, total) == kHttpError);
}


static void
TestValidator()
{
	CHECK(Validator("\"abc\"", "Mon, 14 Dec 2026 06:59:39 GMT") == "\"abc\"");
	CHECK(Validator(" \"abc\" ", "") == "\"abc\"");
	CHECK(Validator("W/\"abc\"", "Mon, 14 Dec 2026 06:59:39 GMT")
		== "Mon, 14 Dec 2026 06:59:39 GMT");
	CHECK(Validator("W/\"abc\"", "") == "");
	CHECK(Validator("abc", "") == "");
	CHECK(Validator("", "") == "");
}


static void
TestRangeSupport()
{
	CHECK(RangeSupport("bytes") == 1);
	CHECK(RangeSupport(" Bytes ") == 1);
	CHECK(RangeSupport("other, bytes") == 1);
	CHECK(RangeSupport("none") == -1);
	CHECK(RangeSupport("NONE") == -1);
	CHECK(RangeSupport("items") == -1);
	CHECK(RangeSupport("") == 0);
}


static void
TestRetryDelay()
{
	CHECK(RetryDelay(0) == 0);
	int last = 0;
	for (int i = 1; i <= kAutomaticTries; i++) {
		CHECK(RetryDelay(i) > last);
		last = RetryDelay(i);
	}
	CHECK(last <= 60);
	CHECK(RetryDelay(kAutomaticTries + 1) == 0);
	CHECK(RetryDelay(-3) == 0);
}


int
main()
{
	TestContentRange();
	TestDecide();
	TestValidator();
	TestRangeSupport();
	TestRetryDelay();
	printf("resume_test: %d checks, %d failed\n", sChecks, sFailures);
	return sFailures == 0 ? 0 : 1;
}
