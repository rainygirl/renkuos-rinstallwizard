// Host tests for src/Preflight.cpp, the decisions of the system check
// before an install. Run by tests/run-host-tests.sh.

#include "Preflight.h"

#include <stdio.h>

#include <string>
#include <vector>

using namespace preflight;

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

#define CHECK_EQ(a, b) \
	do { \
		sChecks++; \
		std::string _a = (a), _b = (b); \
		if (_a != _b) { \
			sFailures++; \
			fprintf(stderr, "%s:%d: FAILED: %s == %s\n  got  \"%s\"\n  want \"%s\"\n", \
				__FILE__, __LINE__, #a, #b, _a.c_str(), _b.c_str()); \
		} \
	} while (0)


static void
TestTeams()
{
	CHECK_EQ(ProgramName("/boot/system/servers/package_daemon"), "package_daemon");
	CHECK_EQ(ProgramName("pkgman install -y foo.hpkg"), "pkgman");
	CHECK_EQ(ProgramName("/boot/system/apps/HaikuDepot"), "HaikuDepot");
	CHECK_EQ(ProgramName(""), "");
	CHECK(IsPackageTool("pkgman"));
	CHECK(IsPackageTool("HaikuDepot"));
	CHECK(IsPackageTool("SoftwareUpdater"));
	CHECK(!IsPackageTool("package_daemon"));
	CHECK(!IsPackageTool("Tracker"));
}


static void
TestTransactions()
{
	const long long boot = 1765000000LL;
	std::vector<AdminEntry> entries;
	entries.push_back(AdminEntry(".", boot + 50));
	entries.push_back(AdminEntry("activated-packages", boot + 10));
	entries.push_back(AdminEntry("state_2026-12-01_10:00:00", boot - 9000));
	std::string which = "unchanged";
	CHECK(ClassifyTransactions(entries, boot, false, &which) == kNoTransaction);
	CHECK(ClassifyTransactions(entries, boot, true, &which) == kNoTransaction);
	CHECK_EQ(which, "unchanged");

	// Older than this boot: a leftover, not in the way.
	entries.push_back(AdminEntry("transaction-3", boot - 3600));
	CHECK(ClassifyTransactions(entries, boot, false, &which)
		== kTransactionLeftover);
	CHECK_EQ(which, "transaction-3");
	// A package tool runs: it may be its own.
	CHECK(ClassifyTransactions(entries, boot, true, &which) == kTransactionBusy);

	// One from this session and nothing running: restart first. The newest
	// one decides and is named.
	entries.push_back(AdminEntry("transaction-7", boot + 120));
	CHECK(ClassifyTransactions(entries, boot, false, &which)
		== kTransactionThisBoot);
	CHECK_EQ(which, "transaction-7");
	CHECK(ClassifyTransactions(entries, boot, false, NULL)
		== kTransactionThisBoot);
}


static void
TestSpace()
{
	const long long MiB = 1024LL * 1024;
	CHECK(SpaceLevel(10000 * MiB, 50 * MiB) == kOK);
	CHECK(SpaceLevel(50 * MiB + kSpaceMargin, 50 * MiB) == kOK);
	CHECK(SpaceLevel(50 * MiB + kSpaceMargin - 1, 50 * MiB) == kWarn);
	CHECK(SpaceLevel(50 * MiB + kSpaceReserve, 50 * MiB) == kWarn);
	CHECK(SpaceLevel(50 * MiB + kSpaceReserve - 1, 50 * MiB) == kFail);
	CHECK(SpaceLevel(10 * MiB, 0) == kFail);
	CHECK(SpaceLevel(10 * MiB, -5) == kFail);
	CHECK(SpaceLevel(0, 0) == kFail);

	CHECK_EQ(FormatBytes(0), "0 B");
	CHECK_EQ(FormatBytes(1023), "1023 B");
	CHECK_EQ(FormatBytes(1024), "1.0 KiB");
	CHECK_EQ(FormatBytes(1536), "1.5 KiB");
	CHECK_EQ(FormatBytes(300 * 1024), "300 KiB");
	CHECK_EQ(FormatBytes(16 * MiB), "16 MiB");
	CHECK_EQ(FormatBytes(5 * MiB / 2), "2.5 MiB");
	CHECK_EQ(FormatBytes(3 * 1024 * MiB / 2), "1.5 GiB");
}


static void
TestNetwork()
{
	// Only the loopback: offline.
	const char* loopOnly =
		"loop\tHardware type: Local Loopback, Address: none\n"
		"\tinet addr: 127.0.0.1, Mask: 255.0.0.0\n"
		"\tinet6 addr: ::1, Prefix Length: 128\n"
		"\tMTU: 16384, Metric: 0, up loopback link\n";
	CHECK(!HasNetworkAddress(loopOnly));

	// A card without an address, or with only link-local ones.
	std::string noDhcp = std::string(loopOnly)
		+ "\n/dev/net/ipro1000/0\n"
		"\tHardware type: Ethernet, Address: 52:54:00:12:34:56\n"
		"\tMedia type: 1 GBit, 1000BASE-T\n"
		"\tinet addr: 0.0.0.0, Bcast: 0.0.0.0, Mask: 0.0.0.0\n"
		"\tinet6 addr: fe80::5054:ff:fe12:3456, Prefix Length: 64\n"
		"\tMTU: 1500, Metric: 0, up broadcast link auto-configured\n";
	CHECK(!HasNetworkAddress(noDhcp));
	std::string autoIp = std::string(loopOnly)
		+ "/dev/net/rtl81xx/0\n"
		"\tinet addr: 169.254.10.20, Bcast: 169.254.255.255, Mask: 255.255.0.0\n";
	CHECK(!HasNetworkAddress(autoIp));

	std::string dhcp = std::string(loopOnly)
		+ "\n/dev/net/ipro1000/0\n"
		"\tHardware type: Ethernet, Address: 52:54:00:12:34:56\n"
		"\tinet addr: 192.0.2.15, Bcast: 192.0.2.255, Mask: 255.255.255.0\n";
	CHECK(HasNetworkAddress(dhcp));
	std::string v6Only = std::string(loopOnly)
		+ "/dev/net/iprowifi4965/0\n"
		"\tinet addr: 0.0.0.0, Bcast: 0.0.0.0, Mask: 0.0.0.0\n"
		"\tinet6 addr: 2001:db8::5, Prefix Length: 64\n";
	CHECK(HasNetworkAddress(v6Only));
	CHECK(!HasNetworkAddress(""));

	std::vector<std::string> servers = Nameservers(
		"# Added automatically by DHCP\nnameserver 192.0.2.53\n"
		"nameserver\t198.51.100.1 # backup\nsearch example.lan\n");
	CHECK(servers.size() == 2);
	if (servers.size() == 2) {
		CHECK_EQ(servers[0], "192.0.2.53");
		CHECK_EQ(servers[1], "198.51.100.1");
	}
	CHECK(Nameservers("# nothing\n").empty());

	// Version 2: "url" is the identifier, "baseurl" the address.
	CHECK_EQ(RepositoryBaseUrl(
		"cfgversion=2\n\n# the url where the repository data can be accessed.\n"
		"baseurl=https://repo.example.org/arm64/\n\n"
		"identifier=tag:example,2026:apps\n"
		"url=tag:example,2026:apps\npriority=1\n"),
		"https://repo.example.org/arm64");
	// Version 1 (no cfgversion): "url" is both.
	CHECK_EQ(RepositoryBaseUrl("url https://old.example.org/x86_gcc2/current\n"
		"priority 2\n"), "https://old.example.org/x86_gcc2/current");
	CHECK_EQ(RepositoryBaseUrl("cfgversion=2\nidentifier=x\nurl=x\n"), "");
	CHECK_EQ(RepositoryBaseUrl("cfgversion 2\nbaseurl \"https://q.example/r\"\n"),
		"https://q.example/r");

	CHECK_EQ(UrlHost("https://repo.example.org/arm64/repo.sha256"),
		"repo.example.org");
	CHECK_EQ(UrlHost("https://repo.example.org:8443/x"), "repo.example.org");
	CHECK_EQ(UrlHost("http://h.example"), "h.example");

	CHECK_EQ(DownloadProbeUrl("https://github.com/owner/repo"),
		"https://api.github.com/");
	CHECK_EQ(DownloadProbeUrl("owner/repo"), "https://api.github.com/");
	CHECK_EQ(DownloadProbeUrl("  https://files.example.org/a/foo-1.0-1-any.hpkg "),
		"https://files.example.org/a/foo-1.0-1-any.hpkg");
	CHECK_EQ(DownloadProbeUrl("https://files.example.org/foo.hpkg?raw=1"),
		"https://files.example.org/foo.hpkg?raw=1");
	CHECK_EQ(DownloadProbeUrl("http://files.example.org/foo.hpkg"), "");
	CHECK_EQ(DownloadProbeUrl(""), "");

	// Any answer from a server is a server that is there ...
	CHECK(ClassifyProbe(kProbeAnswered, 200, true, true, true) == kReachable);
	CHECK(ClassifyProbe(kProbeAnswered, 403, false, true, true) == kReachable);
	CHECK(ClassifyProbe(kProbeAnswered, 404, false, true, true) == kReachable);
	// ... unless a repository's file must be there.
	CHECK(ClassifyProbe(kProbeAnswered, 404, true, true, true) == kNotThere);
	CHECK(ClassifyProbe(kProbeAnswered, 503, false, true, true) == kServerError);
	CHECK(ClassifyProbe(kProbeAnswered, 0, false, true, true) == kOddAnswer);
	// DNS failure vs no network at all.
	CHECK(ClassifyProbe(kProbeNameNotFound, 0, true, true, true) == kNameFailed);
	CHECK(ClassifyProbe(kProbeNameNotFound, 0, true, true, false) == kNoNameserver);
	CHECK(ClassifyProbe(kProbeNameNotFound, 0, true, false, true) == kOffline);
	CHECK(ClassifyProbe(kProbeUnreachable, 0, true, true, true) == kNoRoute);
	CHECK(ClassifyProbe(kProbeUnreachable, 0, true, false, false) == kOffline);
	CHECK(ClassifyProbe(kProbeRefused, 0, true, true, true) == kConnectionRefused);
	CHECK(ClassifyProbe(kProbeTimedOut, 0, true, true, true) == kNoAnswer);
	CHECK(ClassifyProbe(kProbeCertificate, 0, true, true, true)
		== kCertificateProblem);
	CHECK(ClassifyProbe(kProbeSecureFailed, 0, true, true, true)
		== kSecureConnectionFailed);
	CHECK(ClassifyProbe(kProbeBadAnswer, 0, true, true, true) == kOddAnswer);
}


static void
TestClock()
{
	CHECK(ClockLooksWrong(0));				// 1970: a lost CMOS battery
	CHECK(ClockLooksWrong(1704067200LL));	// 2024-01-01
	CHECK(!ClockLooksWrong(1735689600LL));	// 2025-01-01
	CHECK(!ClockLooksWrong(1797000000LL));	// late 2026
}


static void
TestPlanDownloads()
{
	std::vector<std::string> lines;
	lines.push_back("install package libfoo-1.2-1 from repository HaikuPorts");
	lines.push_back("install package myapp-2.0-1 from local file");
	lines.push_back("upgrade package libbar-1.0-1 to 1.1-2 from repository RENKU Apps");
	lines.push_back("upgrade package myapp-1.0-1 to 2.0-1 from local file");
	lines.push_back("uninstall package oldthing-0.1-1");
	lines.push_back("reinstall package libbaz_x86-3-1 from repository HaikuPorts");
	lines.push_back("garbage");
	std::vector<Download> downloads = PlanDownloads(lines);
	CHECK(downloads.size() == 3);
	if (downloads.size() == 3) {
		CHECK_EQ(downloads[0].name, "libfoo");
		CHECK_EQ(downloads[0].version, "1.2-1");
		CHECK_EQ(downloads[0].repository, "HaikuPorts");
		CHECK_EQ(downloads[1].name, "libbar");
		CHECK_EQ(downloads[1].version, "1.1-2");
		CHECK_EQ(downloads[1].repository, "RENKU Apps");
		CHECK_EQ(downloads[2].name, "libbaz_x86");
		CHECK_EQ(downloads[2].version, "3-1");
	}
	CHECK(PlanDownloads(std::vector<std::string>()).empty());

	Download d;
	d.name = "libfoo";
	d.version = "1.2-1";
	std::vector<std::string> secondary(1, "x86");
	std::vector<std::string> names = DownloadFileNames(d, "x86_gcc2", secondary);
	CHECK(names.size() == 3);
	if (names.size() == 3) {
		CHECK_EQ(names[0], "libfoo-1.2-1-x86_gcc2.hpkg");
		CHECK_EQ(names[1], "libfoo-1.2-1-any.hpkg");
		CHECK_EQ(names[2], "libfoo-1.2-1-x86.hpkg");
	}
	CHECK(DownloadFileNames(d, "arm64", std::vector<std::string>()).size() == 2);
}


int
main()
{
	TestTeams();
	TestTransactions();
	TestSpace();
	TestNetwork();
	TestClock();
	TestPlanDownloads();
	printf("preflight: %d checks, %d failed\n", sChecks, sFailures);
	return sFailures == 0 ? 0 : 1;
}
