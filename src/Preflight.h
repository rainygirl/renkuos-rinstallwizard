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

// The margin kept on top of what an install needs: kSpaceReserve, or a
// tenth of the need when that is more (a guess at the size is only a guess).
long long SpaceReserve(long long neededBytes);

// What a volume must have free for neededBytes, the margin included.
long long SpaceRequired(long long neededBytes);

Level SpaceLevel(long long freeBytes, long long neededBytes);

// A volume as the check sees it: an id (its dev_t), the name Tracker shows,
// and what is free on it.
struct VolumeSpace {
	long long device;
	std::string label;
	long long freeBytes;
	bool writable;

	VolumeSpace() : device(-1), freeBytes(0), writable(true) {}
	VolumeSpace(long long d, const std::string& l, long long f, bool w = true)
		: device(d), label(l), freeBytes(f), writable(w) {}
};

// What one volume has to take before a download and install.
struct SpaceNeed {
	long long device;
	long long bytes;
	bool download;		// the download is saved there
	bool install;		// pkgman puts the package there

	SpaceNeed() : device(-1), bytes(0), download(false), install(false) {}
};

// The download is saved on downloadDevice; pkgman then copies the package
// onto the volume of the install location (packagefs mounts it as it is,
// so that copy is what it takes when installed). The install location is
// not chosen yet, so every device in targetDevices gets it. A volume that
// is both gets both.
std::vector<SpaceNeed> SpaceNeeds(long long downloadDevice,
	const std::vector<long long>& targetDevices, long long downloadBytes,
	long long installBytes);

// When the download does not fit where it would go: another writable volume
// that can take it (and is not one the install needs, which would then be
// short itself), the one with the most room. -1 when there is none.
int AlternativeDownloadVolume(const std::vector<VolumeSpace>& volumes,
	long long downloadDevice, const std::vector<long long>& targetDevices,
	long long downloadBytes);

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

// --- will it run here? -------------------------------------------------------

enum ArchitectureFit {
	kArchitectureFits,
	kArchitectureSource,		// source code, nothing to run
	kArchitectureNeedsSecondary,// built for x86 (gcc 13) on a gcc2 system
								// without the x86 secondary architecture
	kArchitectureOther			// another kind of computer
};

// primary/secondary: getarch and getarch -s.
ArchitectureFit FitArchitecture(const std::string& packageArchitecture,
	const std::string& primary, const std::vector<std::string>& secondary);

// The architecture an .hpkg file name ends with: "foo-1.0-1-x86_64.hpkg"
// -> "x86_64". Empty for a name without one.
std::string FileNameArchitecture(const std::string& fileName);

// For a package file of another architecture, the names the same package
// would have for this computer, best first: the primary architecture, the
// secondary ones (a gcc2 hybrid's "<name>_x86-...-x86_gcc2.hpkg", the way
// HaikuPorts and pkgman.rainygirl.com name them, and "-x86.hpkg"), then
// "any". Empty when the name has no version and architecture.
std::vector<std::string> AlternativeFileNames(const std::string& fileName,
	const std::string& primary, const std::vector<std::string>& secondary);

// "https://host/dir/foo-1-x86_64.hpkg?x=1" with another file name:
// "https://host/dir/<name>" (the query is dropped).
std::string ReplaceFileName(const std::string& url, const std::string& name);

// A requirement as `package list -i` prints it: "haiku", "lib:libssl",
// "haiku == r1~beta6_hrev60072_269_dirty", "haiku>=r1~beta4_hrev56578_59-1".
struct Requirement {
	std::string name;
	std::string op;			// "", "==", "!=", "<", "<=", ">", ">="
	std::string version;
};

bool ParseRequirement(const std::string& text, Requirement& out);

// Whether the system package itself is meant: "haiku", or "haiku_<arch>"
// of a secondary architecture ("haiku_x86"). Not haiku_devel and the like.
bool IsSystemRequirement(const std::string& name);

// Whether `installed` (a package version, revision included) meets
// `op version`. A version without a revision (as "== r1~beta6_hrev60072")
// leaves the revision out of the comparison, as pkgman's solver does.
bool VersionSatisfies(const std::string& installed, const std::string& op,
	const std::string& version);

// "r1~beta6_hrev60072_269_dirty-1" -> "hrev60072_269"; empty when the
// version names no hrev.
std::string HrevOf(const std::string& version);

enum SystemFit {
	kSystemFits,
	kSystemNotInstalled,	// the system package was not found
	kSystemExactBuild,		// "==": made for one system build, not this one
	kSystemTooOld,			// ">=" / ">": needs a newer system
	kSystemTooNew,			// "<=" / "<": made for older systems
	kSystemExcluded			// "!=": not for this very build
};

// One requirement on the system package against the installed version of
// it (empty: not found).
SystemFit FitSystem(const Requirement& requirement,
	const std::string& installedVersion);

} // namespace preflight

#endif
