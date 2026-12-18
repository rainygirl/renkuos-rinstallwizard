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


static void
TestSpaceNeeds()
{
	const long long MiB = 1024LL * 1024;
	// A tenth of a large need is kept free, at least kSpaceReserve.
	CHECK(SpaceReserve(0) == kSpaceReserve);
	CHECK(SpaceReserve(50 * MiB) == kSpaceReserve);
	CHECK(SpaceReserve(1000 * MiB) == 100 * MiB);
	CHECK(SpaceRequired(1000 * MiB) == 1100 * MiB);
	CHECK(SpaceRequired(-3) == kSpaceReserve);
	CHECK(SpaceLevel(1100 * MiB - 1, 1000 * MiB) == kFail);
	CHECK(SpaceLevel(1100 * MiB, 1000 * MiB) == kOK);

	// Download folder, system and home all on the boot volume: the
	// download and pkgman's copy, once.
	std::vector<long long> targets;
	targets.push_back(3);
	targets.push_back(3);
	std::vector<SpaceNeed> needs = SpaceNeeds(3, targets, 40 * MiB, 40 * MiB);
	CHECK(needs.size() == 1);
	if (needs.size() == 1) {
		CHECK(needs[0].device == 3);
		CHECK(needs[0].bytes == 80 * MiB);
		CHECK(needs[0].download && needs[0].install);
	}
	// The download on another volume: each gets its part.
	needs = SpaceNeeds(7, targets, 40 * MiB, 40 * MiB);
	CHECK(needs.size() == 2);
	if (needs.size() == 2) {
		CHECK(needs[0].device == 7 && needs[0].bytes == 40 * MiB);
		CHECK(needs[0].download && !needs[0].install);
		CHECK(needs[1].device == 3 && needs[1].bytes == 40 * MiB);
		CHECK(!needs[1].download && needs[1].install);
	}
	// Home on a volume of its own: both could get the package.
	targets[1] = 9;
	needs = SpaceNeeds(3, targets, 10 * MiB, 10 * MiB);
	CHECK(needs.size() == 2);
	if (needs.size() == 2) {
		CHECK(needs[0].bytes == 20 * MiB);
		CHECK(needs[1].device == 9 && needs[1].bytes == 10 * MiB);
	}
	// A dropped file: nothing is downloaded.
	needs = SpaceNeeds(-1, std::vector<long long>(1, 3), 0, 5 * MiB);
	CHECK(needs.size() == 1 && needs[0].bytes == 5 * MiB && !needs[0].download);
	// Unknown sizes count as nothing (the margin still applies).
	needs = SpaceNeeds(3, std::vector<long long>(1, 3), -1, -1);
	CHECK(needs.size() == 1 && needs[0].bytes == 0);

	// Where else the download could go.
	std::vector<VolumeSpace> volumes;
	volumes.push_back(VolumeSpace(3, "\"Haiku\"", 30 * MiB));
	volumes.push_back(VolumeSpace(5, "\"CD\"", 900 * MiB, false));
	volumes.push_back(VolumeSpace(7, "\"Scratch\"", 200 * MiB));
	volumes.push_back(VolumeSpace(8, "\"Stick\"", 60 * MiB));
	std::vector<long long> boot(1, 3);
	CHECK(AlternativeDownloadVolume(volumes, 3, boot, 40 * MiB) == 2);
	// Read-only and too small ones are not offered.
	CHECK(AlternativeDownloadVolume(volumes, 3, boot, 500 * MiB) == -1);
	// Neither a volume the install itself needs.
	std::vector<long long> both(boot);
	both.push_back(7);
	CHECK(AlternativeDownloadVolume(volumes, 3, both, 40 * MiB) == 3);
	CHECK(AlternativeDownloadVolume(volumes, 3, both, 50 * MiB) == -1);
	CHECK(AlternativeDownloadVolume(std::vector<VolumeSpace>(), 3, boot, 1)
		== -1);
}


static void
TestArchitecture()
{
	std::vector<std::string> none;
	std::vector<std::string> x86(1, "x86");
	CHECK(FitArchitecture("x86_64", "x86_64", none) == kArchitectureFits);
	CHECK(FitArchitecture("any", "arm64", none) == kArchitectureFits);
	CHECK(FitArchitecture("", "arm64", none) == kArchitectureFits);
	CHECK(FitArchitecture("source", "x86_64", none) == kArchitectureSource);
	CHECK(FitArchitecture("x86_64", "arm64", none) == kArchitectureOther);
	CHECK(FitArchitecture("arm64", "x86_64", none) == kArchitectureOther);
	// The gcc2 hybrid: x86 packages need its secondary architecture.
	CHECK(FitArchitecture("x86", "x86_gcc2", x86) == kArchitectureFits);
	CHECK(FitArchitecture("x86_gcc2", "x86_gcc2", x86) == kArchitectureFits);
	CHECK(FitArchitecture("x86", "x86_gcc2", none)
		== kArchitectureNeedsSecondary);
	CHECK(FitArchitecture("x86_64", "x86_gcc2", x86) == kArchitectureOther);
	CHECK(FitArchitecture("x86", "x86_64", none) == kArchitectureOther);

	CHECK_EQ(FileNameArchitecture("foo-1.0-1-x86_64.hpkg"), "x86_64");
	CHECK_EQ(FileNameArchitecture("foo_x86-1.0-1-x86_gcc2.hpkg"), "x86_gcc2");
	CHECK_EQ(FileNameArchitecture("foo.hpkg"), "");
	CHECK_EQ(FileNameArchitecture("foo-1.0-1-any.zip"), "");

	std::vector<std::string> names = AlternativeFileNames(
		"rclone-1.76.0-3-x86_64.hpkg", "arm64", none);
	CHECK(names.size() == 2);
	if (names.size() == 2) {
		CHECK_EQ(names[0], "rclone-1.76.0-3-arm64.hpkg");
		CHECK_EQ(names[1], "rclone-1.76.0-3-any.hpkg");
	}
	names = AlternativeFileNames("rmemo-1.0.0-1-x86_64.hpkg", "x86_gcc2", x86);
	CHECK(names.size() == 4);
	if (names.size() == 4) {
		CHECK_EQ(names[0], "rmemo-1.0.0-1-x86_gcc2.hpkg");
		CHECK_EQ(names[1], "rmemo_x86-1.0.0-1-x86_gcc2.hpkg");
		CHECK_EQ(names[2], "rmemo_x86-1.0.0-1-x86.hpkg");
		CHECK_EQ(names[3], "rmemo-1.0.0-1-any.hpkg");
	}
	// From a secondary-architecture package to a 64-bit system.
	names = AlternativeFileNames("rmemo_x86-1.0.0-1-x86_gcc2.hpkg", "x86_64",
		none);
	CHECK(names.size() == 2);
	if (names.size() == 2)
		CHECK_EQ(names[0], "rmemo-1.0.0-1-x86_64.hpkg");
	CHECK(AlternativeFileNames("foo.hpkg", "x86_64", none).empty());
	CHECK(AlternativeFileNames("-1-x86_64.hpkg", "x86_64", none).empty());

	CHECK_EQ(ReplaceFileName("https://h.example/x86_64/packages/a-1-1-x86_64"
		".hpkg", "a-1-1-arm64.hpkg"),
		"https://h.example/x86_64/packages/a-1-1-arm64.hpkg");
	CHECK_EQ(ReplaceFileName("https://h.example/d/a.hpkg?raw=1#x", "b.hpkg"),
		"https://h.example/d/b.hpkg");
}


static void
TestSystemRequirement()
{
	Requirement r;
	CHECK(ParseRequirement("haiku", r));
	CHECK_EQ(r.name, "haiku");
	CHECK_EQ(r.op, "");
	CHECK(ParseRequirement("haiku == r1~beta6_hrev60072_269_dirty", r));
	CHECK_EQ(r.name, "haiku");
	CHECK_EQ(r.op, "==");
	CHECK_EQ(r.version, "r1~beta6_hrev60072_269_dirty");
	CHECK(ParseRequirement("  haiku>=r1~beta4_hrev56578_59-1 ", r));
	CHECK_EQ(r.op, ">=");
	CHECK_EQ(r.version, "r1~beta4_hrev56578_59-1");
	CHECK(ParseRequirement("lib:libssl >= 3", r));
	CHECK_EQ(r.name, "lib:libssl");
	CHECK(ParseRequirement("haiku_x86 = r1~beta5", r));
	CHECK_EQ(r.op, "==");
	CHECK(!ParseRequirement("haiku =>< r1", r));
	CHECK(!ParseRequirement("haiku >=", r));
	CHECK(!ParseRequirement("", r));
	CHECK(!ParseRequirement(">= 1", r));

	CHECK(IsSystemRequirement("haiku"));
	CHECK(IsSystemRequirement("haiku_x86"));
	CHECK(!IsSystemRequirement("haiku_devel"));
	CHECK(!IsSystemRequirement("haiku_loader"));
	CHECK(!IsSystemRequirement("haikuports"));
	CHECK(!IsSystemRequirement("macbook_fnkey"));

	const std::string vm = "r1~beta6_hrev60072_221-1";
	const std::string built = "r1~beta6_hrev60072_269_dirty-1";
	// "==" without a revision: any revision of that build.
	CHECK(VersionSatisfies(built, "==", "r1~beta6_hrev60072_269_dirty"));
	CHECK(!VersionSatisfies(vm, "==", "r1~beta6_hrev60072_269_dirty"));
	CHECK(!VersionSatisfies(built, "==", "r1~beta6_hrev60072_269_dirty-2"));
	CHECK(VersionSatisfies(vm, ">=", "r1~beta4_hrev56578_59"));
	CHECK(VersionSatisfies(vm, ">=", "r1~beta6_hrev60072_221"));
	CHECK(!VersionSatisfies(vm, ">=", "r1~beta6_hrev60177"));
	CHECK(VersionSatisfies(vm, "<", "r1~beta6_hrev60177"));
	CHECK(!VersionSatisfies(vm, "<=", "r1~beta5_hrev57937"));
	CHECK(VersionSatisfies(vm, "!=", "r1~beta6_hrev60072_269_dirty"));
	// A release is later than its betas.
	CHECK(VersionSatisfies("r1-1", ">", "r1~beta6_hrev60177"));
	CHECK(VersionSatisfies(vm, "", ""));

	CHECK_EQ(HrevOf(built), "hrev60072_269");
	CHECK_EQ(HrevOf("r1~beta4_hrev56578_59-1"), "hrev56578_59");
	CHECK_EQ(HrevOf("r1~beta6_hrev60177-1"), "hrev60177");
	CHECK_EQ(HrevOf("1.0.0-1"), "");
	CHECK_EQ(HrevOf("hrevx"), "");

	ParseRequirement("haiku == r1~beta6_hrev60072_269_dirty", r);
	CHECK(FitSystem(r, vm) == kSystemExactBuild);
	CHECK(FitSystem(r, built) == kSystemFits);
	CHECK(FitSystem(r, "") == kSystemNotInstalled);
	ParseRequirement("haiku>=r1~beta6_hrev60177", r);
	CHECK(FitSystem(r, vm) == kSystemTooOld);
	ParseRequirement("haiku > r1~beta6_hrev60072_221-1", r);
	CHECK(FitSystem(r, vm) == kSystemTooOld);
	ParseRequirement("haiku<=r1~beta5", r);
	CHECK(FitSystem(r, vm) == kSystemTooNew);
	ParseRequirement("haiku != r1~beta6_hrev60072_221", r);
	CHECK(FitSystem(r, vm) == kSystemExcluded);
	ParseRequirement("haiku", r);
	CHECK(FitSystem(r, vm) == kSystemFits);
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
	TestSpaceNeeds();
	TestArchitecture();
	TestSystemRequirement();
	printf("preflight: %d checks, %d failed\n", sChecks, sFailures);
	return sFailures == 0 ? 0 : 1;
}
