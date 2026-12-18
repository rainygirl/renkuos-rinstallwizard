// Host test of Http::Fetch (src/HttpClient.cpp, built with tests/hostshim/
// for BSocket) against tests/resume_server.py: downloads that are cut off
// in the middle and fetched again, resuming with Range where the server
// allows it and starting over where it does not, always ending with the
// server's exact bytes. Run by tests/run-host-tests.sh:
//
//   http_resume_test <port> <scratch directory>

#include "HttpClient.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>
#include <vector>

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

static const size_t kSize = 300000;
static std::string sBase;
static std::string sDir;


// The bytes resume_server.py serves.
static std::string
Expected()
{
	std::string data(kSize, '\0');
	for (size_t i = 0; i < kSize; i++)
		data[i] = (char)((i * 7 + i / 251) % 256);
	return data;
}


static std::string
ReadFile(const std::string& path)
{
	std::string data;
	FILE* file = fopen(path.c_str(), "rb");
	if (file == NULL)
		return data;
	char buffer[65536];
	size_t n;
	while ((n = fread(buffer, 1, sizeof(buffer), file)) > 0)
		data.append(buffer, n);
	fclose(file);
	return data;
}


struct Run {
	int interruptions = 0;
	std::vector<long long> starts;	// where each body went on
	Http::FetchResult last = Http::kFetchFailed;
	Http::Download download;
	std::string error;
};


// Fetch until it is done or fails, at most `tries` times.
static Run
FetchAll(const std::string& name, int tries = 5)
{
	Run run;
	run.download.url = sBase + name;
	run.download.path = sDir + name;
	std::vector<long long>* starts = &run.starts;
	run.download.onStart = [starts](long long from) { starts->push_back(from); };
	long long lastTotal = -2;
	for (int i = 0; i < tries; i++) {
		run.last = Http::Fetch(run.download,
			[&lastTotal](off_t, off_t total) { lastTotal = total; },
			run.error);
		if (run.last != Http::kFetchInterrupted)
			break;
		run.interruptions++;
		// The bytes so far stay in the file.
		struct stat st;
		CHECK(stat(run.download.path.c_str(), &st) == 0
			&& (long long)st.st_size == run.download.have);
		CHECK(Http::IsNetworkFailure(run.download.failure));
	}
	// Progress was told the whole size.
	if (run.last == Http::kFetchDone && name != "/chunked"
			&& name != "/nolength")
		CHECK(lastTotal == (long long)kSize);
	return run;
}


static void
CheckWhole(const Run& run, const char* name)
{
	CHECK(run.last == Http::kFetchDone);
	CHECK(run.download.have == (long long)kSize);
	CHECK(run.download.total == (long long)kSize);
	bool same = ReadFile(run.download.path) == Expected();
	if (!same)
		fprintf(stderr, "%s: the file differs from the server's\n", name);
	CHECK(same);
}


int
main(int argc, char** argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: %s <port> <directory>\n", argv[0]);
		return 2;
	}
	sBase = std::string("http://127.0.0.1:") + argv[1];
	sDir = argv[2];

	// Cut once, then the rest with Range and If-Range.
	Run r = FetchAll("/ranged");
	CheckWhole(r, "ranged");
	CHECK(r.interruptions == 1);
	CHECK(r.starts.size() == 2 && r.starts[0] == 0 && r.starts[1] == 100000);
	CHECK(r.download.ranges == 1);
	CHECK(!r.download.startedOver);
	CHECK(r.download.validator == "\"riw-test-1\"");

	// Cut twice: the second piece goes on from where the first resume broke.
	r = FetchAll("/ranged2");
	CheckWhole(r, "ranged2");
	CHECK(r.interruptions == 2);
	CHECK(r.starts.size() == 3 && r.starts[1] == 100000
		&& r.starts[2] == 100000 + 200000 / 3);

	// A server without ranges: the second try is the whole file again.
	r = FetchAll("/norange");
	CheckWhole(r, "norange");
	CHECK(r.interruptions == 1);
	CHECK(r.starts.size() == 2 && r.starts[1] == 0);
	CHECK(r.download.ranges == -1);
	CHECK(r.download.startedOver);

	// The file changed on the server between the tries: If-Range does not
	// match, so the new file comes whole and nothing of the old one stays.
	r = FetchAll("/changed");
	CheckWhole(r, "changed");
	CHECK(r.download.startedOver);
	CHECK(r.starts.size() == 2 && r.starts[1] == 0);

	// A 206 for another piece than asked: asked again without a range.
	r = FetchAll("/bad206");
	CheckWhole(r, "bad206");
	CHECK(r.download.startedOver);

	// A weak ETag: Last-Modified goes in If-Range instead, and that resumes.
	r = FetchAll("/weak");
	CheckWhole(r, "weak");
	CHECK(r.download.validator == "Mon, 14 Dec 2026 06:59:39 GMT");
	CHECK(r.starts.size() == 2 && r.starts[1] == 100000);

	// Chunked, no length: a cut is still a cut, not a short file. With no
	// ETag or date to put in If-Range the second try is the whole file.
	r = FetchAll("/chunked");
	CheckWhole(r, "chunked");
	CHECK(r.interruptions == 1);
	CHECK(r.starts.size() == 2 && r.starts[1] == 0);
	CHECK(r.download.startedOver);
	CHECK(r.download.ranges == -1);

	// No length at all: a reset is not taken for the end of the file.
	r = FetchAll("/nolength");
	CheckWhole(r, "nolength");
	CHECK(r.interruptions == 1);
	CHECK(r.starts.size() == 2 && r.starts[1] == 0);

	// A file left from before (another download of that name) is not
	// continued: the first Fetch writes it new.
	{
		std::string path = sDir + "/ranged";
		FILE* file = fopen(path.c_str(), "wb");
		fputs("old bytes that are not ours", file);
		fclose(file);
		r = FetchAll("/ranged");	// uncut by now
		CheckWhole(r, "leftover");
		CHECK(r.starts.size() == 1 && r.starts[0] == 0);
	}

	// HTTP errors are failures, and the file goes.
	r = FetchAll("/missing");
	CHECK(r.last == Http::kFetchFailed);
	CHECK(r.error == "The server answered 404.");
	CHECK(access((sDir + "/missing").c_str(), F_OK) != 0);

	// Nobody listening: a network failure, tried again later.
	{
		Http::Download d;
		d.url = "http://127.0.0.1:1/x";
		d.path = sDir + "/refused";
		std::string error;
		CHECK(Http::Fetch(d, Http::ProgressFunc(), error)
			== Http::kFetchInterrupted);
		CHECK(d.failure == Http::kFailRefused);
		CHECK(d.have == 0);
		CHECK(error == "Cannot connect to 127.0.0.1.");
	}

	CHECK(!Http::IsNetworkFailure(Http::kFailCertificate));
	CHECK(!Http::IsNetworkFailure(Http::kFailProtocol));
	CHECK(!Http::IsNetworkFailure(Http::kFailNone));
	CHECK(Http::IsNetworkFailure(Http::kFailCutOff));
	CHECK(Http::IsNetworkFailure(Http::kFailName));

	printf("http_resume_test: %d checks, %d failed\n", sChecks, sFailures);
	return sFailures == 0 ? 0 : 1;
}
