#ifndef RIW_PREFLIGHT_H
#define RIW_PREFLIGHT_H

#include <string>
#include <vector>

// The system check R InstallWizard runs before it installs anything, the
// way R AppMarket's System check (renku-doctor) looks at a system: what is
// read from it (team names, the administrative/ folder, free space,
// ifconfig, resolv.conf, the repository configs, how a connection went) is
// gathered in SystemCheck.cpp; what that means is decided here, as plain
// functions of it, so tests/preflight_test.cpp runs all of it on a
// development host.

namespace preflight {

enum Level {
	kOK,
	kWarn,		// the user may go on
	kFail		// the install is not started
};

// --- package_daemon and the other package tools ----------------------------

// The program a team runs, from its args ("/boot/system/servers/
// package_daemon -x" -> "package_daemon").
std::string ProgramName(const std::string& args);

// pkgman, HaikuDepot, SoftwareUpdater: programs that change packages.
bool IsPackageTool(const std::string& program);

// --- unfinished package changes ----------------------------------------------

// An entry of a packages/administrative folder, with its modification time
// (seconds since 1970).
struct AdminEntry {
	std::string name;
	long long modified;

	AdminEntry() : modified(0) {}
	AdminEntry(const std::string& n, long long m) : name(n), modified(m) {}
};

enum TransactionState {
	kNoTransaction,
	kTransactionBusy,		// one is there and a package tool runs now
	kTransactionThisBoot,	// left since this boot, nothing runs: restart
	kTransactionLeftover	// older than this boot: an interrupted install
};

// What the transaction-* entries say. bootTime in seconds since 1970;
// *which gets the newest such entry's name.
TransactionState ClassifyTransactions(const std::vector<AdminEntry>& entries,
	long long bootTime, bool packageToolRunning, std::string* which);

// --- free space --------------------------------------------------------------

// Never fill a volume closer than this, whatever the packages need.
const long long kSpaceReserve = 16LL * 1024 * 1024;
// Below this much to spare after the install it is a warning.
const long long kSpaceMargin = 100LL * 1024 * 1024;

Level SpaceLevel(long long freeBytes, long long neededBytes);

// "12 KiB", "3.4 MiB", "1.2 GiB" (one decimal below 10).
std::string FormatBytes(long long bytes);

// --- the network -------------------------------------------------------------

// Whether ifconfig lists an interface other than loop with a usable
// address: IPv4 other than 0.0.0.0 / 127.x / 169.254.x (no DHCP answer), or
// a global IPv6 one.
bool HasNetworkAddress(const std::string& ifconfigOutput);

// The "nameserver" addresses of a resolv.conf.
std::vector<std::string> Nameservers(const std::string& resolvConf);

// A package repository config (settings/package-repositories/<name>):
// "baseurl" (cfgversion=2) or "url" (version 1), "key=value" or
// "key value" lines. Empty when it has none.
std::string RepositoryBaseUrl(const std::string& config);

// "https://host:port/path" -> "host".
std::string UrlHost(const std::string& url);

// What to try to reach before downloading what the user typed: a direct
// .hpkg link itself, GitHub's API for anything else. Empty for input the
// download would refuse anyway (http://).
std::string DownloadProbeUrl(const std::string& input);

// How a short request (HEAD) went; see Http::Head.
enum ProbeOutcome {
	kProbeAnswered,			// any HTTP status
	kProbeNameNotFound,		// the host name did not resolve
	kProbeUnreachable,		// no route to it
	kProbeRefused,
	kProbeTimedOut,
	kProbeCertificate,		// not trusted (a wrong clock, usually)
	kProbeSecureFailed,		// the TLS handshake failed otherwise
	kProbeBadAnswer			// not HTTP, cut off, too many redirects
};

enum Reachability {
	kReachable,
	kOffline,				// no network address at all
	kNoNameserver,			// names do not resolve, and no DNS server is set
	kNameFailed,			// names do not resolve with DNS servers set
	kNoRoute,
	kConnectionRefused,
	kNoAnswer,				// timed out
	kCertificateProblem,
	kSecureConnectionFailed,
	kServerError,			// 5xx
	kNotThere,				// 404 / 410 where repository data should be
	kOddAnswer
};

// What a probe means. requireFound: the URL is a file that must be there
// (a repository's repo.sha256), so 404 counts against it; otherwise any
// status below 500 means the server is there.
Reachability ClassifyProbe(ProbeOutcome outcome, int status,
	bool requireFound, bool haveNetworkAddress, bool haveNameserver);

// --- the clock ---------------------------------------------------------------

// A clock before 2025 makes every certificate look not yet valid.
bool ClockLooksWrong(long long secondsSince1970);

// --- pkgman's plan -----------------------------------------------------------

// A package pkgman's plan would download from a repository.
struct Download {
	std::string name;
	std::string version;
	std::string repository;
};

// The "install package <n>-<v> from repository <r>" and "upgrade package
// <n>-<old> to <new> from repository <r>" lines of pkgman's plan (as
// PlanReport::changes holds them).
std::vector<Download> PlanDownloads(const std::vector<std::string>& lines);

// The file names a download may have in the repository's packages/ folder:
// <name>-<version>-<arch>.hpkg for the primary architecture, "any" and the
// secondary ones, in that order.
std::vector<std::string> DownloadFileNames(const Download& download,
	const std::string& primary, const std::vector<std::string>& secondary);

} // namespace preflight

#endif
