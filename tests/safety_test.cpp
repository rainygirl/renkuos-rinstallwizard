// Host tests for the checks in src/Safety.cpp and src/Crypto.cpp: package
// info, versions, the signed list, release checksums, installed versions and
// pkgman's plan. Run by tests/run-host-tests.sh, which also hands it files
// from the live repository:
//
//   safety_test <tests/fixtures> [<dir with SHA256SUMS, SHA256SUMS.sig,
//                package.hpkg, package-path>]

#include "Crypto.h"
#include "Safety.h"

#include <stdio.h>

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


static std::vector<std::string>
List(const char* a, const char* b = NULL, const char* c = NULL)
{
	std::vector<std::string> list;
	if (a != NULL)
		list.push_back(a);
	if (b != NULL)
		list.push_back(b);
	if (c != NULL)
		list.push_back(c);
	return list;
}


static void
TestKeys()
{
	CHECK_EQ(PublicKeyFingerprint(safeops::kTrustedKeys[0]),
		"1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323");
	CHECK_EQ(PublicKeyFingerprint(safeops::kTrustedKeys[1]),
		"6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a");
	CHECK(safeops::kTrustedKeyCount == 2);
	CHECK_EQ(PublicKeyFingerprint("not a key"), "");
	CHECK_EQ(Sha256OfData("abc"),
		"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	// Garbage signatures are refused, not crashed on.
	CHECK(VerifySignedList("x", "") < 0);
	CHECK(VerifySignedList("x", "!!!!") < 0);
	CHECK(VerifySignedList("x", std::string(88, 'A')) < 0);
}


static void
TestPackageAttributes()
{
	const char* output =
		"package-attributes:\n"
		"\tname: fliqlo\n"
		"\tsummary: A flip clock screen saver\n"
		"\tdescription: Fliqlo for RenkuOS is a flip clock: version: 9\n"
		"\tvendor: RENKU\n"
		"\tpackager: RENKU <renku@localhost>\n"
		"\tarchitecture: x86_gcc2\n"
		"\tversion: 1.0.0-1\n"
		"\tcopyright: 2026 rainygirl\n"
		"\tlicense: MIT\n"
		"\tURL: https://github.com/rainygirl/renkuos-fliqlo\n"
		"\tprovides: fliqlo = 1.0.0\n"
		"\trequires: haiku_x86\n"
		"\trequires: lib:libssl_x86 >= 3\n"
		"\t\tname: nested\n"
		"\t\tversion: 7\n";
	PackageAttributes a;
	CHECK(ParsePackageAttributes(output, a));
	CHECK_EQ(a.name, "fliqlo");
	CHECK_EQ(a.version, "1.0.0-1");
	CHECK_EQ(a.architecture, "x86_gcc2");
	CHECK_EQ(a.vendor, "RENKU");
	CHECK_EQ(a.packager, "RENKU <renku@localhost>");
	CHECK_EQ(a.summary, "A flip clock screen saver");
	CHECK(a.requirements.size() == 2);
	if (a.requirements.size() == 2) {
		CHECK_EQ(a.requirements[0], "haiku_x86");
		CHECK_EQ(a.requirements[1], "lib:libssl_x86 >= 3");
	}
	CHECK_EQ(CanonicalFileName(a), "fliqlo-1.0.0-1-x86_gcc2.hpkg");

	PackageAttributes empty;
	CHECK(!ParsePackageAttributes("garbage\nmore: \n", empty));
}


static void
TestVersions()
{
	CHECK(CompareVersions("1.0.0-1", "1.0.0-1") == 0);
	CHECK(CompareVersions("1.0.0-1", "1.0.0-2") < 0);
	CHECK(CompareVersions("1.0.0-10", "1.0.0-9") > 0);
	CHECK(CompareVersions("1.10", "1.9") > 0);
	CHECK(CompareVersions("1.0~beta1", "1.0") < 0);
	CHECK(CompareVersions("1.0~beta2-1", "1.0~beta10-1") < 0);
	CHECK(CompareVersions("2", "1.9.9") > 0);
	CHECK(CompareVersions("0.30-1", "0.30") > 0);
	CHECK(CompareVersions("114.0.5735.199-26", "114.0.5735.199-3") > 0);
	CHECK(CompareVersions("1.2.3.4", "1.2.3.10") < 0);
	CHECK(CompareVersions("r1~beta4_hrev57937_123-1", "r1~beta4_hrev57937_59-1") > 0);
	CHECK(CompareVersions("1.0a", "1.0b") < 0);
	CHECK(CompareVersions("1.0A", "1.0a") == 0);

	CHECK(CompareInstalled("", "1.0-1") == kNotInstalled);
	CHECK(CompareInstalled("1.0-1", "1.0-2") == kInstalledOlder);
	CHECK(CompareInstalled("1.0-2", "1.0-2") == kInstalledSame);
	CHECK(CompareInstalled("1.1-1", "1.0-2") == kInstalledNewer);
}


static void
TestSignedList()
{
	CHECK_EQ(SignedRepositoryFor("x86_gcc2", "x86_gcc2"), "x86_gcc2");
	CHECK_EQ(SignedRepositoryFor("any", "x86_gcc2"), "x86_gcc2");
	CHECK_EQ(SignedRepositoryFor("x86", "x86_gcc2"), "x86_gcc2");
	CHECK_EQ(SignedRepositoryFor("", "arm64"), "arm64");
	CHECK_EQ(SignedRepositoryFor("x86_64", "x86_64"), "x86_64");
	CHECK_EQ(SignedRepositoryUrl("arm64"), "https://pkgman.rainygirl.com/arm64");

	std::string hash(64, 'a');
	std::string other(64, 'b');
	std::string sumsText = hash + "  packages/foo-1.0-1-x86_64.hpkg\n"
		+ other + "  packages/foo-1.0-1-x86_64.hpkg\n"
		+ std::string(64, 'c') + "  repo\n";
	safeops::SignedSums sums;
	CHECK(safeops::ParseSha256Sums(sumsText, &sums));

	PackageAttributes foo;
	foo.name = "foo";
	foo.version = "1.0-1";
	foo.architecture = "x86_64";
	// Listed under its own name, either published copy.
	CHECK(IsListedInSignedSums(sums, foo, "foo-1.0-1-x86_64.hpkg", hash));
	CHECK(IsListedInSignedSums(sums, foo, "foo-1.0-1-x86_64.hpkg", other));
	CHECK(IsListedInSignedSums(sums, foo, "/tmp/renamed.hpkg", hash));
	// A file whose contents the list does not know.
	CHECK(!IsListedInSignedSums(sums, foo, "foo-1.0-1-x86_64.hpkg",
		std::string(64, 'd')));
	// The same bytes claiming another version are not that version.
	PackageAttributes newer = foo;
	newer.version = "1.1-1";
	CHECK(!IsListedInSignedSums(sums, newer, "foo-1.1-1-x86_64.hpkg", hash));
	// Nor another package's name.
	PackageAttributes bar = foo;
	bar.name = "bar";
	CHECK(!IsListedInSignedSums(sums, bar, "foo-1.0-1-x86_64.hpkg", hash));
	// Index files are not packages.
	PackageAttributes repo;
	repo.name = "repo";
	repo.version = "1";
	CHECK(!IsListedInSignedSums(sums, repo, "repo", std::string(64, 'c')));
	CHECK(!IsListedInSignedSums(sums, foo, "foo-1.0-1-x86_64.hpkg", "nothex"));
}


static void
TestReleaseChecksums()
{
	const char* file = "foo-1.0-1-x86_64.hpkg";
	CHECK(ChecksumAssetRank("foo-1.0-1-x86_64.hpkg.sha256", file) == 2);
	CHECK(ChecksumAssetRank("FOO-1.0-1-x86_64.hpkg.SHA256SUM", file) == 2);
	CHECK(ChecksumAssetRank("SHA256SUMS", file) == 1);
	CHECK(ChecksumAssetRank("sha256sums.txt", file) == 1);
	CHECK(ChecksumAssetRank("bar-1.0-1-x86_64.hpkg.sha256", file) == 0);
	CHECK(ChecksumAssetRank("SHA256SUMS.sig", file) == 0);
	CHECK(ChecksumAssetRank("foo-1.0-1-x86_64.hpkg", file) == 0);

	std::string a(64, 'a'), b(64, 'B'), c(64, 'c');
	CHECK_EQ(FindChecksum(a + "\n", file), a);
	CHECK_EQ(FindChecksum(a + "  " + file + "\n", file), a);
	CHECK_EQ(FindChecksum(b + " *" + file + "\r\n", file), std::string(64, 'b'));
	CHECK_EQ(FindChecksum(c + "  bar.hpkg\n" + a + "  dist/" + file + "\n", file), a);
	CHECK_EQ(FindChecksum(c + "  ./" + file + "\n", file), c);
	CHECK_EQ(FindChecksum("SHA256 (" + std::string(file) + ") = " + a + "\n", file), a);
	CHECK_EQ(FindChecksum(c + "  bar.hpkg\n", file), "");
	// A lone hash among other lines says nothing about this file.
	CHECK_EQ(FindChecksum(a + "\n" + c + "  bar.hpkg\n", file), "");
	CHECK_EQ(FindChecksum("not a checksum\n", file), "");
	CHECK_EQ(FindChecksum("", file), "");
	CHECK_EQ(FindChecksum(c + "  " + file + ".old\n", file), "");
}


static void
TestInstalled()
{
	std::vector<std::string> entries;
	entries.push_back(".");
	entries.push_back("..");
	entries.push_back("haiku-r1~beta6_hrev60072-1");
	entries.push_back("haiku_x86-r1~beta6_hrev60072-1");
	entries.push_back("fliqlo-1.0.0-1");
	entries.push_back("fliqlo_extra-2.0-1");
	CHECK_EQ(FindInstalledVersion(entries, "fliqlo"), "1.0.0-1");
	CHECK_EQ(FindInstalledVersion(entries, "fliqlo_extra"), "2.0-1");
	CHECK_EQ(FindInstalledVersion(entries, "haiku"), "r1~beta6_hrev60072-1");
	CHECK_EQ(FindInstalledVersion(entries, "haiku_x86"), "r1~beta6_hrev60072-1");
	CHECK_EQ(FindInstalledVersion(entries, "fli"), "");
	CHECK_EQ(FindInstalledVersion(entries, "nothing"), "");
}


static void
TestPlan()
{
	const char* header = "100% repochecksum-1 [65 bytes]\n"
		"Validating checksum for RENKU...done.\n"
		"The following changes will be made:\n"
		"  in system:\n";
	const char* footer = "Continue? [yes/no] (yes) : \n";
	std::vector<std::string> foo = List("foo");

	// Installing the file and a dependency from a repository: fine.
	PlanReport r = EvaluatePlan(std::string(header)
		+ "    install package foo-1.0-1 from local file\n"
		"    install package libbar-2.1-1 from repository HaikuPorts\n"
		+ footer, 1, foo);
	CHECK(r.verdict == kPlanGo);
	CHECK(r.changes.size() == 2);

	// An update of the requested package and of a dependency: fine.
	r = EvaluatePlan(std::string(header)
		+ "    upgrade package foo-1.0-1 to 1.1-1 from local file\n"
		"    upgrade package libbar-2.1-1 to 2.2-1 from repository HaikuPorts\n"
		+ footer, 1, foo);
	CHECK(r.verdict == kPlanGo);

	// The system package touched.
	r = EvaluatePlan(std::string(header)
		+ "    install package foo-1.0-1 from local file\n"
		"    upgrade package haiku-r1~beta5-1 to r1~beta6-1 from repository Haiku\n"
		+ footer, 1, foo);
	CHECK(r.verdict == kPlanRefused);
	CHECK(r.details.size() == 1);
	r = EvaluatePlan(std::string(header)
		+ "    install package foo-1.0-1 from local file\n"
		"    uninstall package haiku_loader-r1~beta6-1\n" + footer, 1, foo);
	CHECK(r.verdict == kPlanRefused);
	r = EvaluatePlan(std::string(header)
		+ "    install package haiku_x86-r1~beta6-1 from local file\n" + footer,
		1, List("haiku_x86"));
	CHECK(r.verdict == kPlanRefused);

	// Removing something nobody asked to remove.
	r = EvaluatePlan(std::string(header)
		+ "    install package foo-1.0-1 from local file\n"
		"    uninstall package oldfoo-0.9-1\n" + footer, 1, foo);
	CHECK(r.verdict == kPlanRefused);
	CHECK(r.details.size() == 1 && r.details[0] == "uninstall package oldfoo-0.9-1");

	// Downgrading something else.
	r = EvaluatePlan(std::string(header)
		+ "    install package foo-1.0-1 from local file\n"
		"    upgrade package libbar-2.2-1 to 2.1-1 from repository Other\n"
		+ footer, 1, foo);
	CHECK(r.verdict == kPlanRefused);

	// Downgrading the requested package itself.
	r = EvaluatePlan(std::string(header)
		+ "    upgrade package foo-1.2-1 to 1.0-1 from local file\n" + footer,
		1, foo);
	CHECK(r.verdict == kPlanDowngrade);
	CHECK(r.details.size() == 1);

	// A reinstall of the same version is not a removal.
	r = EvaluatePlan(std::string(header)
		+ "    reinstall package foo-1.0-1 from local file\n" + footer, 1, foo);
	CHECK(r.verdict == kPlanGo);

	// Nothing to do.
	r = EvaluatePlan("Nothing to do.\n", 0, foo);
	CHECK(r.verdict == kPlanNothingToDo);

	// Unmet requirements: the solver's problems, then pkgman waits for a
	// choice, gets "n" and the end of input.
	r = EvaluatePlan("Encountered problems:\n"
		"problem 1: nothing provides lib:libmissing_x86>=2 needed by foo-1.0-1\n"
		"  solution 1:\n"
		"    - do not install \"providing foo\"\n"
		"Please select a solution, skip the problem for now or quit.\n"
		"select [1/s/q]: *** invalid input\n"
		"select [1/s/q]: ", 1, foo);
	CHECK(r.verdict == kPlanProblems);
	CHECK(r.missingRequirements);
	CHECK(r.details.size() == 1
		&& r.details[0] == "lib:libmissing_x86>=2 (needed by foo-1.0-1)");

	r = EvaluatePlan("Encountered problems:\n"
		"problem 1: package foo-1.0-1 conflicts with bar provided by bar-1-1\n"
		"select [1/s/q]: ", 1, foo);
	CHECK(r.verdict == kPlanProblems);
	CHECK(!r.missingRequirements);

	// pkgman crashed (Abort) before it asked: nothing was changed.
	r = EvaluatePlan(std::string(header)
		+ "    install package foo-1.0-1 from local file\n", 134, foo);
	CHECK(r.verdict == kPlanCrashed);
	CHECK(!r.details.empty() && r.details.back() == "pkgman: signal 6 (Abort)");
	r = EvaluatePlan("", 139, foo);
	CHECK(r.verdict == kPlanCrashed);
	r = EvaluatePlan("", -1, foo);
	CHECK(r.verdict == kPlanCrashed);

	// It stopped by itself: what it said.
	r = EvaluatePlan("Error: the package file is damaged\n", 1, foo);
	CHECK(r.verdict == kPlanNoPlan);
	CHECK(r.details.size() == 1 && r.details[0] == "Error: the package file is damaged");
	r = EvaluatePlan("", 1, foo);
	CHECK(r.verdict == kPlanNoPlan);
	CHECK(r.details.size() == 1 && r.details[0] == "pkgman: exit status 1");
}


// pkgman's own output, captured on an x86_gcc2 machine (Korean locale:
// the repository lines are translated, the plan is not).
static void
TestRecordedPlans(const std::string& fixtures)
{
	std::string text;
	CHECK(safeops::ReadFile(fixtures + "/plan-upgrade-from-file.txt", &text));
	PlanReport r = EvaluatePlan(text, 1, List("msvdx_firmware"));
	CHECK(r.verdict == kPlanGo);
	CHECK(r.changes.size() == 1 && r.changes[0]
		== "upgrade package msvdx_firmware-0.30-1 to 0.30-99 from local file");
	// The same plan for a package nobody asked for is a refusal: 0.30-99 is
	// newer, but an unrequested upgrade is fine, so make it a downgrade.
	std::string reversed = text;
	size_t at = reversed.find("0.30-1 to 0.30-99");
	CHECK(at != std::string::npos);
	if (at != std::string::npos)
		reversed.replace(at, 17, "0.30-99 to 0.30-1");
	r = EvaluatePlan(reversed, 1, List("other"));
	CHECK(r.verdict == kPlanRefused);
	r = EvaluatePlan(reversed, 1, List("msvdx_firmware"));
	CHECK(r.verdict == kPlanDowngrade);

	CHECK(safeops::ReadFile(fixtures + "/plan-missing-requirement.txt", &text));
	r = EvaluatePlan(text, 1, List("msvdx_firmware"));
	CHECK(r.verdict == kPlanProblems);
	CHECK(r.missingRequirements);
	CHECK(r.details.size() == 1 && r.details[0]
		== "lib:libriw_missing_test (needed by msvdx_firmware-0.30-98)");
}


// Files from the live repository (tests/run-host-tests.sh).
static void
TestLive(const std::string& dir)
{
	std::string sums, signature, packagePath;
	CHECK(safeops::ReadFile(dir + "/SHA256SUMS", &sums));
	CHECK(safeops::ReadFile(dir + "/SHA256SUMS.sig", &signature));
	CHECK(safeops::ReadFile(dir + "/package-path", &packagePath));
	packagePath = safeops::Trim(packagePath);

	int key = VerifySignedList(sums, signature);
	CHECK(key >= 0);
	printf("live list verified with key %d\n", key);
	// One changed byte and it no longer verifies.
	std::string tampered = sums;
	tampered[tampered.size() / 2] ^= 1;
	CHECK(VerifySignedList(tampered, signature) < 0);

	safeops::SignedSums list;
	CHECK(safeops::ParseSha256Sums(sums, &list));

	std::string sha = Sha256OfFile(dir + "/package.hpkg");
	CHECK(safeops::IsSha256Hex(sha));
	CHECK(safeops::SumsAllow(list, packagePath, sha));

	// The package as R InstallWizard sees it: name-version-arch from its
	// file name (its .PackageInfo says the same).
	std::string file = packagePath.substr(packagePath.rfind('/') + 1);
	std::string stem = file.substr(0, file.size() - 5);
	size_t archDash = stem.rfind('-');
	std::string nameVersion = stem.substr(0, archDash);
	PackageAttributes a;
	a.architecture = stem.substr(archDash + 1);
	a.name = nameVersion.substr(0, nameVersion.find('-'));
	a.version = nameVersion.substr(nameVersion.find('-') + 1);
	CHECK(IsListedInSignedSums(list, a, dir + "/package.hpkg", sha));

	// A modified copy is not.
	std::string bytes;
	CHECK(safeops::ReadFile(dir + "/package.hpkg", &bytes));
	bytes[bytes.size() - 1] ^= 1;
	CHECK(safeops::WriteFile(dir + "/modified.hpkg", bytes));
	std::string modifiedSha = Sha256OfFile(dir + "/modified.hpkg");
	CHECK(modifiedSha != sha && safeops::IsSha256Hex(modifiedSha));
	CHECK(!IsListedInSignedSums(list, a, dir + "/" + file, modifiedSha));
}


int
main(int argc, char** argv)
{
	TestKeys();
	TestPackageAttributes();
	TestVersions();
	TestSignedList();
	TestReleaseChecksums();
	TestInstalled();
	TestPlan();
	if (argc > 1)
		TestRecordedPlans(argv[1]);
	if (argc > 2)
		TestLive(argv[2]);

	printf("%d checks, %d failed\n", sChecks, sFailures);
	return sFailures == 0 ? 0 : 1;
}
