#ifndef RIW_SYSTEM_CHECK_H
#define RIW_SYSTEM_CHECK_H

#include "PackageTools.h"
#include "Preflight.h"

#include <string>
#include <vector>

// The system check before an install: reads the system, decides with
// Preflight.cpp and says what it found the way R AppMarket's System check
// does -- what is wrong, then what to do about it. Blocking (it waits for
// the network probes); called from the job threads only.

struct CheckItem {
	preflight::Level level;
	std::string text;		// what is wrong
	std::string fix;		// what to do about it

	CheckItem() : level(preflight::kOK) {}
	CheckItem(preflight::Level l, const std::string& t, const std::string& f)
		: level(l), text(t), fix(f) {}
};

struct SystemCheckRequest {
	// Something will be downloaded first (a GitHub address or a link):
	// probeUrl must answer, and the download folder must take files.
	bool download;
	std::string probeUrl;
	std::string downloadDirectory;
	// Bytes the packages about to be installed take (0 when not known yet).
	long long packageBytes;

	SystemCheckRequest() : download(false), packageBytes(0) {}
};

// Everything that can be checked before pkgman is asked: pkgman and
// package_daemon, unfinished package changes, free space, the clock, the
// network and the configured repositories.
std::vector<CheckItem> RunSystemCheck(const SystemCheckRequest& request);

// Free space on the volumes of these paths for `bytes` more.
std::vector<CheckItem> CheckFreeSpace(long long bytes,
	const std::vector<std::string>& paths);

// Before a download: room for the download in downloadDirectory and for
// the install (pkgman's copy) on the volumes of both install locations,
// with a margin; a size below 0 is not known. When the download alone does
// not fit and another volume can take it, downloadDirectory is changed to a
// folder there and *moved says so (the install may still be short).
std::vector<CheckItem> CheckDownloadSpace(long long downloadBytes,
	long long installBytes, std::string& downloadDirectory, bool* moved,
	std::string* movedTo);

// Whether the package can run on this system: its architecture, and what
// it requires of the system package itself ("haiku == <build>" for
// drivers made for one build). Empty when nothing is wrong.
std::vector<CheckItem> CheckCompatibility(const PackageInfo& info);

// What a configured repository offers under that name that pkgman would
// install here (it only picks what fits this system), from pkgman's plan.
// False when there is none, or nothing would change.
bool FindRepositoryVersion(const std::string& name, std::string& version,
	std::string& repository);

// What pkgman's plan would download from the repositories, how much that
// is (asked of the repositories with HEAD requests), and whether it fits on
// the target's volume together with localBytes. summary gets a line for the
// log (empty when nothing is downloaded).
std::vector<CheckItem> CheckPlanDownloads(
	const std::vector<std::string>& planLines, InstallTarget target,
	long long localBytes, std::string& summary);

#endif
