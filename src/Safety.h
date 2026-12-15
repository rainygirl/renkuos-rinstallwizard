#ifndef RIW_SAFETY_H
#define RIW_SAFETY_H

#include "SafeOps.h"

#include <string>
#include <vector>

// What R InstallWizard checks before pkgman changes anything, as plain
// functions of text: what `package list -i` printed, the signed SHA256SUMS
// of pkgman.rainygirl.com, a release's checksum file, the active package
// list and pkgman's plan. No Haiku API, so tests/safety_test.cpp runs all
// of it on a development host; Jobs.cpp does the I/O and asks the user.

// --- the package itself -----------------------------------------------------

struct PackageAttributes {
	std::string name;
	std::string version;
	std::string architecture;
	std::string summary;
	std::string vendor;
	std::string packager;
	std::vector<std::string> requirements;
};

// `package list -i` output: "\tname: foo" and so on under
// "package-attributes:". The first name/version/... wins; every "requires:"
// line is kept. False when there is no name.
bool ParsePackageAttributes(const std::string& output, PackageAttributes& out);

// Compares two package versions the way BPackageVersion::Compare does
// (major.minor.micro~prerelease-revision, natural order inside each part, a
// pre-release before the release): <0, 0, >0.
int CompareVersions(const std::string& a, const std::string& b);

// "<name>-<version>-<architecture>.hpkg", the name pkgman and the
// repository give the file.
std::string CanonicalFileName(const PackageAttributes& attributes);

// --- the signed repository --------------------------------------------------

// The pkgman.rainygirl.com repository (arm64, x86_64, x86_gcc2) that would
// carry a package of that architecture on a system whose primary
// architecture is `primary`: "any" packages and the gcc2 hybrid's "x86"
// ones live in the primary architecture's.
std::string SignedRepositoryFor(const std::string& packageArchitecture,
	const std::string& primary);

// "https://pkgman.rainygirl.com/<repository>".
std::string SignedRepositoryUrl(const std::string& repository);

// Whether the signed list names this package, under its canonical file
// name or the name the file has here, with this SHA-256.
bool IsListedInSignedSums(const safeops::SignedSums& sums,
	const PackageAttributes& attributes, const std::string& fileName,
	const std::string& sha256);

// --- a release's checksum file ----------------------------------------------

// How well a release asset name serves as a checksum for `fileName`: 2 for
// "<file>.sha256" / "<file>.sha256sum", 1 for a list (SHA256SUMS,
// SHA256SUMS.txt, sha256sums.txt, checksums.sha256), 0 for none.
int ChecksumAssetRank(const std::string& assetName, const std::string& fileName);

// The SHA-256 a checksum file gives for `fileName`: a lone hash, "<hash>
// <name>" / "<hash> *<name>" lines (any directory in the name ignored) or
// BSD-style "SHA256 (<name>) = <hash>". A lone hash only counts in a file
// that names nothing else. Empty when it has none for it.
std::string FindChecksum(const std::string& text, const std::string& fileName);

// --- what is installed ------------------------------------------------------

// The version of `name` among "name-version" entries (the names in
// package-links): package names never contain '-'. Empty when absent.
std::string FindInstalledVersion(const std::vector<std::string>& entries,
	const std::string& name);

enum InstalledRelation {
	kNotInstalled,
	kInstalledOlder,		// an update: fine
	kInstalledSame,
	kInstalledNewer
};

InstalledRelation CompareInstalled(const std::string& installedVersion,
	const std::string& packageVersion);

// --- pkgman's plan ----------------------------------------------------------

enum PlanVerdict {
	kPlanGo,				// only the requested packages and what they need
	kPlanNothingToDo,
	kPlanRefused,			// system packages, unrequested removals/downgrades
	kPlanDowngrade,			// a requested package would go down a version
	kPlanProblems,			// the solver's problems (unmet requirements, ...)
	kPlanCrashed,			// pkgman died before it asked
	kPlanNoPlan				// it stopped without a plan for another reason
};

struct PlanReport {
	PlanVerdict verdict;
	// The plan's lines, as pkgman printed them (kPlanGo and refusals).
	std::vector<std::string> changes;
	// kPlanRefused, kPlanDowngrade: the offending lines; kPlanProblems: the
	// problems ("lib:libfoo (needed by foo-1.0-1)" for a missing
	// requirement); kPlanCrashed, kPlanNoPlan: the end of pkgman's output
	// and how it ended.
	std::vector<std::string> details;
	// kPlanProblems: at least one was "nothing provides".
	bool missingRequirements;

	PlanReport() : verdict(kPlanNoPlan), missingRequirements(false) {}
};

// `echo n | pkgman install ...` output and the shell's exit status
// (128 + signal when pkgman was killed), with the package names the user
// asked for.
PlanReport EvaluatePlan(const std::string& output, int exitStatus,
	const std::vector<std::string>& requested);

#endif
