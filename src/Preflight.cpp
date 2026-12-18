#include "Preflight.h"

#include "Safety.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <algorithm>

namespace preflight {

namespace {

std::string
Trim(const std::string& text)
{
	size_t start = text.find_first_not_of(" \t\r\n");
	if (start == std::string::npos)
		return std::string();
	size_t end = text.find_last_not_of(" \t\r\n");
	return text.substr(start, end - start + 1);
}


bool
StartsWith(const std::string& text, const char* prefix)
{
	return text.compare(0, strlen(prefix), prefix) == 0;
}


std::vector<std::string>
Lines(const std::string& text)
{
	std::vector<std::string> lines;
	size_t pos = 0;
	while (pos < text.size()) {
		size_t end = text.find('\n', pos);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(pos, end - pos);
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);
		lines.push_back(line);
		pos = end + 1;
	}
	return lines;
}


std::vector<std::string>
Words(const std::string& text)
{
	std::vector<std::string> words;
	size_t pos = 0;
	while (pos < text.size()) {
		while (pos < text.size() && isspace((unsigned char)text[pos]))
			pos++;
		size_t end = pos;
		while (end < text.size() && !isspace((unsigned char)text[end]))
			end++;
		if (end > pos)
			words.push_back(text.substr(pos, end - pos));
		pos = end;
	}
	return words;
}


bool
IsUsableIPv4(const std::string& address)
{
	unsigned a, b, c, d;
	if (sscanf(address.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) != 4)
		return false;
	if (a == 0 || a == 127)
		return false;
	// 169.254.x.x: made up by the interface when DHCP did not answer.
	if (a == 169 && b == 254)
		return false;
	return true;
}


bool
IsUsableIPv6(const std::string& address)
{
	std::string lower;
	for (size_t i = 0; i < address.size(); i++)
		lower += (char)tolower((unsigned char)address[i]);
	if (lower.empty() || lower == "::" || lower == "::1")
		return false;
	// Link-local (fe80::/10) reaches nothing beyond the cable.
	if (StartsWith(lower, "fe8") || StartsWith(lower, "fe9")
		|| StartsWith(lower, "fea") || StartsWith(lower, "feb"))
		return false;
	return true;
}

} // namespace


// --- package_daemon and the other package tools ----------------------------

std::string
ProgramName(const std::string& args)
{
	std::vector<std::string> words = Words(args);
	if (words.empty())
		return std::string();
	std::string first = words[0];
	size_t slash = first.rfind('/');
	return slash == std::string::npos ? first : first.substr(slash + 1);
}


bool
IsPackageTool(const std::string& program)
{
	return program == "pkgman" || program == "HaikuDepot"
		|| program == "SoftwareUpdater";
}


// --- unfinished package changes ----------------------------------------------

TransactionState
ClassifyTransactions(const std::vector<AdminEntry>& entries, long long bootTime,
	bool packageToolRunning, std::string* which)
{
	bool any = false;
	long long newest = 0;
	for (size_t i = 0; i < entries.size(); i++) {
		if (!StartsWith(entries[i].name, "transaction-"))
			continue;
		if (!any || entries[i].modified > newest) {
			newest = entries[i].modified;
			if (which != NULL)
				*which = entries[i].name;
		}
		any = true;
	}
	if (!any)
		return kNoTransaction;
	if (packageToolRunning)
		return kTransactionBusy;
	return newest >= bootTime ? kTransactionThisBoot : kTransactionLeftover;
}


// --- free space --------------------------------------------------------------

long long
SpaceReserve(long long neededBytes)
{
	long long tenth = neededBytes > 0 ? neededBytes / 10 : 0;
	return tenth > kSpaceReserve ? tenth : kSpaceReserve;
}


long long
SpaceRequired(long long neededBytes)
{
	if (neededBytes < 0)
		neededBytes = 0;
	return neededBytes + SpaceReserve(neededBytes);
}


Level
SpaceLevel(long long freeBytes, long long neededBytes)
{
	if (neededBytes < 0)
		neededBytes = 0;
	if (freeBytes < SpaceRequired(neededBytes))
		return kFail;
	if (freeBytes < neededBytes + kSpaceMargin)
		return kWarn;
	return kOK;
}


std::vector<SpaceNeed>
SpaceNeeds(long long downloadDevice, const std::vector<long long>& targetDevices,
	long long downloadBytes, long long installBytes)
{
	if (downloadBytes < 0)
		downloadBytes = 0;
	if (installBytes < 0)
		installBytes = 0;
	std::vector<SpaceNeed> needs;
	if (downloadDevice >= 0) {
		SpaceNeed need;
		need.device = downloadDevice;
		need.bytes = downloadBytes;
		need.download = true;
		needs.push_back(need);
	}
	for (size_t i = 0; i < targetDevices.size(); i++) {
		if (targetDevices[i] < 0)
			continue;
		SpaceNeed* found = NULL;
		for (size_t j = 0; j < needs.size(); j++) {
			if (needs[j].device == targetDevices[i])
				found = &needs[j];
		}
		if (found == NULL) {
			SpaceNeed need;
			need.device = targetDevices[i];
			needs.push_back(need);
			found = &needs.back();
		}
		// Home and system on one volume: one install, not two.
		if (!found->install) {
			found->install = true;
			found->bytes += installBytes;
		}
	}
	return needs;
}


int
AlternativeDownloadVolume(const std::vector<VolumeSpace>& volumes,
	long long downloadDevice, const std::vector<long long>& targetDevices,
	long long downloadBytes)
{
	int best = -1;
	for (size_t i = 0; i < volumes.size(); i++) {
		const VolumeSpace& volume = volumes[i];
		if (!volume.writable || volume.device == downloadDevice
			|| std::find(targetDevices.begin(), targetDevices.end(),
				volume.device) != targetDevices.end())
			continue;
		if (SpaceLevel(volume.freeBytes, downloadBytes) == kFail)
			continue;
		if (best < 0 || volume.freeBytes > volumes[best].freeBytes)
			best = (int)i;
	}
	return best;
}


std::string
FormatBytes(long long bytes)
{
	static const char* const kUnits[] = { "KiB", "MiB", "GiB", "TiB" };
	char text[32];
	if (bytes < 1024) {
		snprintf(text, sizeof(text), "%lld B", bytes < 0 ? 0 : bytes);
		return text;
	}
	double value = bytes / 1024.0;
	int unit = 0;
	while (value >= 1024.0 && unit < 3) {
		value /= 1024.0;
		unit++;
	}
	if (value < 10.0)
		snprintf(text, sizeof(text), "%.1f %s", value, kUnits[unit]);
	else
		snprintf(text, sizeof(text), "%.0f %s", value, kUnits[unit]);
	return text;
}


// --- the network -------------------------------------------------------------

bool
HasNetworkAddress(const std::string& ifconfigOutput)
{
	// An interface's name starts a line; its details are indented:
	//   /dev/net/ipro1000/0
	//   	Hardware type: Ethernet, Address: 52:54:00:12:34:56
	//   	inet addr: 192.0.2.15, Bcast: 192.0.2.255, Mask: 255.255.255.0
	//   	inet6 addr: fe80::5054:ff:fe12:3456, Prefix Length: 64
	std::vector<std::string> lines = Lines(ifconfigOutput);
	std::string interface;
	for (size_t i = 0; i < lines.size(); i++) {
		const std::string& line = lines[i];
		if (line.empty())
			continue;
		if (!isspace((unsigned char)line[0])) {
			std::vector<std::string> words = Words(line);
			interface = words.empty() ? std::string() : words[0];
			continue;
		}
		if (interface.empty() || interface == "loop")
			continue;
		std::string text = Trim(line);
		bool v6 = StartsWith(text, "inet6 addr:");
		if (!v6 && !StartsWith(text, "inet addr:"))
			continue;
		std::string address = Trim(text.substr(v6 ? 11 : 10));
		size_t comma = address.find(',');
		if (comma != std::string::npos)
			address = Trim(address.substr(0, comma));
		if (v6 ? IsUsableIPv6(address) : IsUsableIPv4(address))
			return true;
	}
	return false;
}


std::vector<std::string>
Nameservers(const std::string& resolvConf)
{
	std::vector<std::string> servers;
	std::vector<std::string> lines = Lines(resolvConf);
	for (size_t i = 0; i < lines.size(); i++) {
		std::vector<std::string> words = Words(lines[i]);
		if (words.size() >= 2 && words[0] == "nameserver")
			servers.push_back(words[1]);
	}
	return servers;
}


std::string
RepositoryBaseUrl(const std::string& config)
{
	std::string baseUrl, url;
	int version = 1;
	std::vector<std::string> lines = Lines(config);
	for (size_t i = 0; i < lines.size(); i++) {
		std::string line = Trim(lines[i]);
		if (line.empty() || line[0] == '#')
			continue;
		size_t split = line.find_first_of("= \t");
		if (split == std::string::npos)
			continue;
		std::string key = Trim(line.substr(0, split));
		std::string value = Trim(line.substr(split + 1));
		if (!value.empty() && value[0] == '=')
			value = Trim(value.substr(1));
		if (value.size() >= 2 && value[0] == '"'
			&& value[value.size() - 1] == '"')
			value = value.substr(1, value.size() - 2);
		if (key == "cfgversion")
			version = atoi(value.c_str());
		else if (key == "baseurl" && baseUrl.empty())
			baseUrl = value;
		else if (key == "url" && url.empty())
			url = value;
	}
	// In version 2 "url" is a copy of the identifier, not an address.
	std::string result = version >= 2 ? baseUrl : url;
	while (!result.empty() && result[result.size() - 1] == '/')
		result.erase(result.size() - 1);
	return result;
}


std::string
UrlHost(const std::string& url)
{
	size_t start = url.find("://");
	start = start == std::string::npos ? 0 : start + 3;
	size_t end = url.find_first_of(":/?#", start);
	if (end == std::string::npos)
		end = url.size();
	return url.substr(start, end - start);
}


std::string
DownloadProbeUrl(const std::string& rawInput)
{
	std::string input = Trim(rawInput);
	if (input.empty() || StartsWith(input, "http://"))
		return std::string();
	if (StartsWith(input, "https://")) {
		std::string path = input.substr(0, input.find('?'));
		if (path.size() > 5 && path.compare(path.size() - 5, 5, ".hpkg") == 0)
			return input;
	}
	return "https://api.github.com/";
}


Reachability
ClassifyProbe(ProbeOutcome outcome, int status, bool requireFound,
	bool haveNetworkAddress, bool haveNameserver)
{
	switch (outcome) {
		case kProbeAnswered:
			if (status >= 500)
				return kServerError;
			if (requireFound && (status == 404 || status == 410))
				return kNotThere;
			if (status < 100)
				return kOddAnswer;
			return kReachable;
		case kProbeNameNotFound:
			if (!haveNetworkAddress)
				return kOffline;
			return haveNameserver ? kNameFailed : kNoNameserver;
		case kProbeUnreachable:
			return haveNetworkAddress ? kNoRoute : kOffline;
		case kProbeRefused:
			return kConnectionRefused;
		case kProbeTimedOut:
			return haveNetworkAddress ? kNoAnswer : kOffline;
		case kProbeCertificate:
			return kCertificateProblem;
		case kProbeSecureFailed:
			return kSecureConnectionFailed;
		case kProbeBadAnswer:
			return kOddAnswer;
	}
	return kOddAnswer;
}


// --- the clock ---------------------------------------------------------------

bool
ClockLooksWrong(long long secondsSince1970)
{
	// 2025-01-01 00:00:00 UTC
	return secondsSince1970 < 1735689600LL;
}


// --- pkgman's plan -----------------------------------------------------------

std::vector<Download>
PlanDownloads(const std::vector<std::string>& lines)
{
	std::vector<Download> downloads;
	for (size_t i = 0; i < lines.size(); i++) {
		std::vector<std::string> words = Words(lines[i]);
		// install package <n>-<v> from repository <r...>
		// upgrade package <n>-<old> to <new> from repository <r...>
		if (words.size() < 3 || words[1] != "package")
			continue;
		size_t from;
		std::string version;
		if (words[0] == "install" || words[0] == "reinstall") {
			from = 3;
		} else if (words[0] == "upgrade" && words.size() >= 5
			&& words[3] == "to") {
			version = words[4];
			from = 5;
		} else
			continue;
		if (words.size() < from + 3 || words[from] != "from"
			|| words[from + 1] != "repository")
			continue;
		Download download;
		size_t dash = words[2].find('-');
		if (dash == std::string::npos)
			continue;
		download.name = words[2].substr(0, dash);
		download.version = version.empty() ? words[2].substr(dash + 1) : version;
		// A repository name may have spaces ("RENKU Apps").
		for (size_t w = from + 2; w < words.size(); w++)
			download.repository += (w > from + 2 ? " " : "") + words[w];
		downloads.push_back(download);
	}
	return downloads;
}


std::vector<std::string>
DownloadFileNames(const Download& download, const std::string& primary,
	const std::vector<std::string>& secondary)
{
	std::vector<std::string> architectures;
	architectures.push_back(primary);
	architectures.push_back("any");
	for (size_t i = 0; i < secondary.size(); i++)
		architectures.push_back(secondary[i]);
	std::vector<std::string> names;
	for (size_t i = 0; i < architectures.size(); i++) {
		if (architectures[i].empty())
			continue;
		names.push_back(download.name + "-" + download.version + "-"
			+ architectures[i] + ".hpkg");
	}
	return names;
}

// --- will it run here? -------------------------------------------------------

ArchitectureFit
FitArchitecture(const std::string& architecture, const std::string& primary,
	const std::vector<std::string>& secondary)
{
	if (architecture.empty() || architecture == "any"
		|| architecture == primary)
		return kArchitectureFits;
	if (architecture == "source")
		return kArchitectureSource;
	if (std::find(secondary.begin(), secondary.end(), architecture)
			!= secondary.end())
		return kArchitectureFits;
	if (architecture == "x86" && primary == "x86_gcc2")
		return kArchitectureNeedsSecondary;
	return kArchitectureOther;
}


std::string
FileNameArchitecture(const std::string& fileName)
{
	if (fileName.size() <= 5
		|| fileName.compare(fileName.size() - 5, 5, ".hpkg") != 0)
		return std::string();
	std::string stem = fileName.substr(0, fileName.size() - 5);
	size_t dash = stem.rfind('-');
	return dash == std::string::npos ? std::string() : stem.substr(dash + 1);
}


std::vector<std::string>
AlternativeFileNames(const std::string& fileName, const std::string& primary,
	const std::vector<std::string>& secondary)
{
	std::vector<std::string> names;
	std::string architecture = FileNameArchitecture(fileName);
	if (architecture.empty())
		return names;
	// name-version-revision-arch: package names have no '-'.
	std::string stem = fileName.substr(0, fileName.size() - 5
		- architecture.size() - 1);
	size_t dash = stem.find('-');
	if (dash == std::string::npos || dash == 0 || dash + 1 >= stem.size())
		return names;
	std::string name = stem.substr(0, dash);
	std::string version = stem.substr(dash + 1);
	// A secondary-architecture package's name ends with _<arch>.
	size_t underscore = name.rfind('_');
	if (underscore != std::string::npos) {
		std::string suffix = name.substr(underscore + 1);
		if (suffix == "x86" || suffix == "x86_gcc2")
			name.erase(underscore);
	}

	std::vector<std::string> candidates;
	if (!primary.empty())
		candidates.push_back(name + "-" + version + "-" + primary);
	for (size_t i = 0; i < secondary.size(); i++) {
		if (secondary[i].empty())
			continue;
		candidates.push_back(name + "_" + secondary[i] + "-" + version + "-"
			+ primary);
		candidates.push_back(name + "_" + secondary[i] + "-" + version + "-"
			+ secondary[i]);
	}
	candidates.push_back(name + "-" + version + "-any");
	for (size_t i = 0; i < candidates.size(); i++) {
		std::string candidate = candidates[i] + ".hpkg";
		if (candidate != fileName
			&& std::find(names.begin(), names.end(), candidate) == names.end())
			names.push_back(candidate);
	}
	return names;
}


std::string
ReplaceFileName(const std::string& url, const std::string& name)
{
	std::string path = url.substr(0, url.find_first_of("?#"));
	size_t slash = path.rfind('/');
	if (slash == std::string::npos)
		return name;
	return path.substr(0, slash + 1) + name;
}


bool
ParseRequirement(const std::string& text, Requirement& out)
{
	out = Requirement();
	std::string trimmed = Trim(text);
	size_t op = trimmed.find_first_of("<>=!");
	out.name = Trim(trimmed.substr(0, op));
	if (out.name.empty() || out.name.find_first_of(" \t") != std::string::npos)
		return false;
	if (op == std::string::npos)
		return true;
	size_t end = trimmed.find_first_not_of("<>=!", op);
	out.op = trimmed.substr(op, end == std::string::npos ? std::string::npos
		: end - op);
	out.version = end == std::string::npos ? std::string()
		: Trim(trimmed.substr(end));
	static const char* const kOperators[] = {
		"==", "!=", "<", "<=", ">", ">=", "="
	};
	bool known = false;
	for (size_t i = 0; i < sizeof(kOperators) / sizeof(kOperators[0]); i++)
		known = known || out.op == kOperators[i];
	if (out.op == "=")
		out.op = "==";
	if (!known || out.version.empty()
		|| out.version.find_first_of(" \t") != std::string::npos) {
		out = Requirement();
		return false;
	}
	return true;
}


bool
IsSystemRequirement(const std::string& name)
{
	if (name == "haiku")
		return true;
	if (!StartsWith(name, "haiku_"))
		return false;
	static const char* const kArchitectures[] = {
		"x86", "x86_gcc2", "x86_64", "arm", "arm64", "riscv64", "ppc",
		"sparc", "m68k", "mipsel"
	};
	std::string suffix = name.substr(6);
	for (size_t i = 0; i < sizeof(kArchitectures) / sizeof(kArchitectures[0]);
			i++) {
		if (suffix == kArchitectures[i])
			return true;
	}
	return false;
}


bool
VersionSatisfies(const std::string& installed, const std::string& op,
	const std::string& version)
{
	if (op.empty())
		return true;
	std::string have = installed;
	if (version.find('-') == std::string::npos) {
		size_t dash = have.rfind('-');
		if (dash != std::string::npos)
			have.erase(dash);
	}
	int diff = CompareVersions(have, version);
	if (op == "==")
		return diff == 0;
	if (op == "!=")
		return diff != 0;
	if (op == "<")
		return diff < 0;
	if (op == "<=")
		return diff <= 0;
	if (op == ">")
		return diff > 0;
	if (op == ">=")
		return diff >= 0;
	return false;
}


std::string
HrevOf(const std::string& version)
{
	size_t start = version.find("hrev");
	if (start == std::string::npos)
		return std::string();
	size_t end = start + 4;
	while (end < version.size() && isdigit((unsigned char)version[end]))
		end++;
	if (end == start + 4)
		return std::string();
	// "_269": the commits after that hrev the build was made from.
	if (end + 1 < version.size() && version[end] == '_'
		&& isdigit((unsigned char)version[end + 1])) {
		end++;
		while (end < version.size() && isdigit((unsigned char)version[end]))
			end++;
	}
	return version.substr(start, end - start);
}


SystemFit
FitSystem(const Requirement& requirement, const std::string& installedVersion)
{
	if (requirement.op.empty())
		return installedVersion.empty() ? kSystemNotInstalled : kSystemFits;
	if (installedVersion.empty())
		return kSystemNotInstalled;
	if (VersionSatisfies(installedVersion, requirement.op, requirement.version))
		return kSystemFits;
	const std::string& op = requirement.op;
	if (op == "==")
		return kSystemExactBuild;
	if (op == ">=" || op == ">")
		return kSystemTooOld;
	if (op == "<=" || op == "<")
		return kSystemTooNew;
	return kSystemExcluded;
}

} // namespace preflight
