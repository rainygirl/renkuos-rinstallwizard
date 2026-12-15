#include "Safety.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <algorithm>

namespace {

bool
StartsWith(const std::string& text, const char* prefix)
{
	return text.compare(0, strlen(prefix), prefix) == 0;
}


std::string
BaseName(const std::string& path)
{
	size_t slash = path.rfind('/');
	return slash == std::string::npos ? path : path.substr(slash + 1);
}


// BPrivate::NaturalCompare: runs of digits compare as numbers, the rest
// without regard to case.
int
NaturalCompare(const std::string& a, const std::string& b)
{
	size_t i = 0, j = 0;
	for (;;) {
		if (i >= a.size())
			return j >= b.size() ? 0 : -1;
		if (j >= b.size())
			return 1;
		bool digitA = isdigit((unsigned char)a[i]) != 0;
		bool digitB = isdigit((unsigned char)b[j]) != 0;
		if (digitA != digitB)
			return strcasecmp(a.c_str() + i, b.c_str() + j) < 0 ? -1 : 1;
		size_t endA = i, endB = j;
		while (endA < a.size() && (isdigit((unsigned char)a[endA]) != 0) == digitA)
			endA++;
		while (endB < b.size() && (isdigit((unsigned char)b[endB]) != 0) == digitB)
			endB++;
		std::string chunkA = a.substr(i, endA - i);
		std::string chunkB = b.substr(j, endB - j);
		if (digitA) {
			chunkA.erase(0, std::min(chunkA.find_first_not_of('0'), chunkA.size()));
			chunkB.erase(0, std::min(chunkB.find_first_not_of('0'), chunkB.size()));
			if (chunkA.size() != chunkB.size())
				return chunkA.size() < chunkB.size() ? -1 : 1;
			int diff = chunkA.compare(chunkB);
			if (diff != 0)
				return diff < 0 ? -1 : 1;
		} else {
			int diff = strcasecmp(chunkA.c_str(), chunkB.c_str());
			if (diff != 0)
				return diff < 0 ? -1 : 1;
		}
		i = endA;
		j = endB;
	}
}


struct Version {
	std::string major, minor, micro, preRelease;
	int revision;
};


Version
SplitVersion(const std::string& text)
{
	Version v;
	v.revision = 0;
	std::string rest = text;
	size_t dash = rest.rfind('-');
	if (dash != std::string::npos) {
		v.revision = atoi(rest.c_str() + dash + 1);
		rest.erase(dash);
	}
	size_t tilde = rest.find('~');
	if (tilde != std::string::npos) {
		v.preRelease = rest.substr(tilde + 1);
		rest.erase(tilde);
	}
	size_t dot = rest.find('.');
	v.major = rest.substr(0, dot);
	if (dot != std::string::npos) {
		rest.erase(0, dot + 1);
		dot = rest.find('.');
		v.minor = rest.substr(0, dot);
		if (dot != std::string::npos)
			v.micro = rest.substr(dot + 1);
	}
	return v;
}

} // namespace


bool
ParsePackageAttributes(const std::string& output, PackageAttributes& out)
{
	out = PackageAttributes();
	std::vector<std::string> lines;
	safeops::SplitLines(output, &lines);
	for (size_t i = 0; i < lines.size(); i++) {
		std::string line = safeops::Trim(lines[i]);
		size_t colon = line.find(':');
		if (colon == std::string::npos)
			continue;
		std::string key = line.substr(0, colon);
		std::string value = safeops::Trim(line.substr(colon + 1));
		if (value.empty())
			continue;
		std::string* field = NULL;
		if (key == "name")
			field = &out.name;
		else if (key == "version")
			field = &out.version;
		else if (key == "architecture")
			field = &out.architecture;
		else if (key == "summary")
			field = &out.summary;
		else if (key == "vendor")
			field = &out.vendor;
		else if (key == "packager")
			field = &out.packager;
		else if (key == "requires")
			out.requirements.push_back(value);
		if (field != NULL && field->empty())
			*field = value;
	}
	return !out.name.empty();
}


int
CompareVersions(const std::string& a, const std::string& b)
{
	Version x = SplitVersion(a);
	Version y = SplitVersion(b);
	int diff = NaturalCompare(x.major, y.major);
	if (diff == 0)
		diff = NaturalCompare(x.minor, y.minor);
	if (diff == 0)
		diff = NaturalCompare(x.micro, y.micro);
	if (diff != 0)
		return diff;
	// No pre-release is later than any pre-release.
	if (x.preRelease.empty() != y.preRelease.empty())
		return x.preRelease.empty() ? 1 : -1;
	diff = NaturalCompare(x.preRelease, y.preRelease);
	if (diff != 0)
		return diff;
	return x.revision < y.revision ? -1 : x.revision > y.revision ? 1 : 0;
}


std::string
CanonicalFileName(const PackageAttributes& attributes)
{
	return attributes.name + "-" + attributes.version + "-"
		+ attributes.architecture + ".hpkg";
}


std::string
SignedRepositoryFor(const std::string& packageArchitecture,
	const std::string& primary)
{
	if (packageArchitecture.empty() || packageArchitecture == "any"
		|| packageArchitecture == "x86")
		return primary;
	return packageArchitecture;
}


std::string
SignedRepositoryUrl(const std::string& repository)
{
	return std::string("https://") + safeops::kSignedHost + "/" + repository;
}


bool
IsListedInSignedSums(const safeops::SignedSums& sums,
	const PackageAttributes& attributes, const std::string& fileName,
	const std::string& sha256)
{
	if (attributes.name.empty() || attributes.version.empty())
		return false;
	if (safeops::SumsAllow(sums, "packages/" + CanonicalFileName(attributes),
			sha256))
		return true;
	// A renamed copy still has to be this package: name-version- prefix.
	std::string base = BaseName(fileName);
	return StartsWith(base, (attributes.name + "-" + attributes.version + "-")
			.c_str())
		&& safeops::SumsAllow(sums, "packages/" + base, sha256);
}


int
ChecksumAssetRank(const std::string& assetName, const std::string& fileName)
{
	std::string lower = safeops::Lower(assetName);
	std::string file = safeops::Lower(fileName);
	if (lower == file + ".sha256" || lower == file + ".sha256sum"
		|| lower == file + ".sha256.txt")
		return 2;
	if (lower == "sha256sums" || lower == "sha256sums.txt"
		|| lower == "sha256sum.txt" || lower == "checksums.sha256"
		|| lower == "checksums-sha256.txt")
		return 1;
	return 0;
}


std::string
FindChecksum(const std::string& text, const std::string& fileName)
{
	std::vector<std::string> lines;
	safeops::SplitLines(text, &lines);
	std::string lone;
	int usable = 0;
	for (size_t i = 0; i < lines.size(); i++) {
		std::string line = safeops::Trim(lines[i]);
		if (line.empty() || line[0] == '#')
			continue;
		usable++;
		// SHA256 (name) = hash
		if (StartsWith(line, "SHA256 (") || StartsWith(line, "SHA256(")) {
			size_t open = line.find('(');
			size_t close = line.rfind(") = ");
			if (close == std::string::npos || close < open)
				continue;
			std::string name = line.substr(open + 1, close - open - 1);
			std::string hash = safeops::Trim(line.substr(close + 4));
			if (BaseName(name) == fileName && safeops::IsSha256Hex(hash))
				return safeops::Lower(hash);
			continue;
		}
		std::vector<std::string> words;
		safeops::SplitWords(line, &words);
		if (words.empty() || !safeops::IsSha256Hex(words[0]))
			continue;
		if (words.size() == 1) {
			lone = safeops::Lower(words[0]);
			continue;
		}
		std::string name = line.substr(line.find(words[0]) + 64);
		name = safeops::Trim(name);
		if (!name.empty() && name[0] == '*')
			name.erase(0, 1);
		if (StartsWith(name, "./"))
			name.erase(0, 2);
		if (BaseName(name) == fileName)
			return safeops::Lower(words[0]);
	}
	return usable == 1 ? lone : std::string();
}


std::string
FindInstalledVersion(const std::vector<std::string>& entries,
	const std::string& name)
{
	std::string prefix = name + "-";
	for (size_t i = 0; i < entries.size(); i++) {
		const std::string& entry = entries[i];
		if (entry.size() > prefix.size() && StartsWith(entry, prefix.c_str())
			&& entry.find('-') == name.size())
			return entry.substr(prefix.size());
	}
	return std::string();
}


InstalledRelation
CompareInstalled(const std::string& installedVersion,
	const std::string& packageVersion)
{
	if (installedVersion.empty())
		return kNotInstalled;
	int diff = CompareVersions(installedVersion, packageVersion);
	return diff < 0 ? kInstalledOlder
		: diff == 0 ? kInstalledSame : kInstalledNewer;
}


namespace {

// The last lines pkgman printed (no prompts) and how it ended.
std::vector<std::string>
OutputTail(const std::string& output, int exitStatus, bool always)
{
	std::vector<std::string> lines;
	safeops::SplitLines(output, &lines);
	std::vector<std::string> tail;
	for (size_t i = lines.size(); i > 0 && tail.size() < 12; i--) {
		std::string line = safeops::Trim(lines[i - 1]);
		if (line.empty() || StartsWith(line, "Continue?")
			|| StartsWith(line, "select [") || line == "*** invalid input")
			continue;
		tail.insert(tail.begin(), line);
	}
	if (always || tail.empty()) {
		char ending[64];
		if (exitStatus < 0)
			snprintf(ending, sizeof(ending), "pkgman: ?");
		else if (exitStatus >= 128) {
			snprintf(ending, sizeof(ending), "pkgman: signal %d%s",
				exitStatus - 128, exitStatus - 128 == 6 ? " (Abort)" : "");
		} else
			snprintf(ending, sizeof(ending), "pkgman: exit status %d", exitStatus);
		tail.push_back(ending);
	}
	return tail;
}


int
CompareForGuard(const std::string& a, const std::string& b)
{
	return CompareVersions(a, b);
}

} // namespace


PlanReport
EvaluatePlan(const std::string& output, int exitStatus,
	const std::vector<std::string>& requested)
{
	PlanReport report;
	safeops::Plan plan;
	safeops::ParsePkgmanPlan(output, &plan);
	for (size_t i = 0; i < plan.changes.size(); i++)
		report.changes.push_back(plan.changes[i].line);

	// The solver's problems come before any plan; pkgman then waits for a
	// choice, gets "n" (not one) and the end of input, and exits.
	std::vector<std::string> lines;
	safeops::SplitLines(output, &lines);
	for (size_t i = 0; i < lines.size(); i++) {
		std::string line = safeops::Trim(lines[i]);
		if (!StartsWith(line, "problem "))
			continue;
		size_t colon = line.find(": ");
		if (colon == std::string::npos)
			continue;
		std::string text = line.substr(colon + 2);
		size_t needed = text.find(" needed by ");
		if (StartsWith(text, "nothing provides ") && needed != std::string::npos) {
			report.missingRequirements = true;
			text = text.substr(17, needed - 17) + " ("
				+ text.substr(needed + 1) + ")";
		} else if (StartsWith(text, "nothing provides requested ")) {
			report.missingRequirements = true;
			text = text.substr(27);
		}
		report.details.push_back(text);
	}

	safeops::PlanOutcome outcome = safeops::ClassifyPlanRun(plan, exitStatus);
	if (outcome == safeops::kPlanNothingToDo) {
		report.details.clear();
		report.verdict = kPlanNothingToDo;
		return report;
	}
	if (outcome != safeops::kPlanListed) {
		if (!report.details.empty() && outcome != safeops::kPlanCrashed) {
			report.verdict = kPlanProblems;
			return report;
		}
		report.verdict = outcome == safeops::kPlanCrashed
			? kPlanCrashed : kPlanNoPlan;
		report.details = OutputTail(output, exitStatus,
			outcome == safeops::kPlanCrashed);
		report.missingRequirements = false;
		return report;
	}
	report.details.clear();
	report.missingRequirements = false;

	safeops::FindUnsafeChanges(plan, requested, false, CompareForGuard,
		&report.details);
	if (!report.details.empty()) {
		report.verdict = kPlanRefused;
		return report;
	}
	for (size_t i = 0; i < plan.changes.size(); i++) {
		const safeops::PlannedChange& change = plan.changes[i];
		if (change.action == "upgrade" && safeops::Contains(requested, change.name)
			&& CompareVersions(change.newVersion, change.version) < 0)
			report.details.push_back(change.line);
	}
	report.verdict = report.details.empty() ? kPlanGo : kPlanDowngrade;
	return report;
}
