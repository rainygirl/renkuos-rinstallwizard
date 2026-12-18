#include "SystemCheck.h"

#include "HttpClient.h"
#include "Safety.h"
#include "Strings.h"

#include <FindDirectory.h>
#include <OS.h>
#include <Directory.h>
#include <Entry.h>
#include <Path.h>
#include <Volume.h>
#include <VolumeRoster.h>
#include <fs_info.h>

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <thread>

using namespace preflight;

namespace {

// Connecting and each read; a repository that takes longer than this to
// say anything is as good as down for an install.
const long long kProbeTimeout = 6000000LL;
// The name lookup has no timeout of its own: whatever has not finished by
// then is taken as no answer.
const bigtime_t kProbeDeadline = 15000000LL;

const char* kCABundle = "/boot/system/data/ssl/CARootCertificates.pem";


// Between two sentences: Japanese puts no space there.
std::string
Gap()
{
	return strcmp(CurrentLanguage(), "ja") == 0 ? "" : " ";
}


std::string
ReadText(const std::string& path, size_t limit = 65536)
{
	std::string text;
	FILE* file = fopen(path.c_str(), "r");
	if (file == NULL)
		return text;
	char buffer[4096];
	size_t n;
	while (text.size() < limit && (n = fread(buffer, 1, sizeof(buffer), file)) > 0)
		text.append(buffer, n);
	fclose(file);
	return text;
}


std::string
Directory(directory_which which, const char* leaf, const char* fallback)
{
	BPath path;
	if (find_directory(which, &path) != B_OK)
		return fallback;
	if (leaf != NULL)
		path.Append(leaf);
	return path.Path();
}


// --- package_daemon, package tools, transactions -----------------------------

struct Teams {
	bool packageDaemon;
	std::vector<std::string> packageTools;

	Teams() : packageDaemon(false) {}
};


Teams
RunningTeams()
{
	Teams teams;
	int32 cookie = 0;
	team_info info;
	std::set<std::string> seen;
	while (get_next_team_info(&cookie, &info) == B_OK) {
		std::string program = ProgramName(info.args);
		if (program == "package_daemon")
			teams.packageDaemon = true;
		else if (IsPackageTool(program) && seen.insert(program).second)
			teams.packageTools.push_back(program);
	}
	return teams;
}


std::string
Join(const std::vector<std::string>& items)
{
	std::string text;
	for (size_t i = 0; i < items.size(); i++)
		text += (i > 0 ? ", " : "") + items[i];
	return text;
}


void
CheckTransactions(const Teams& teams, std::vector<CheckItem>& items)
{
	system_info info;
	long long bootTime = 0;
	if (get_system_info(&info) == B_OK)
		bootTime = info.boot_time / 1000000;

	std::string roots[2] = {
		InstallRoot(kInstallSystem), InstallRoot(kInstallHome)
	};
	for (int r = 0; r < 2; r++) {
		std::string admin = roots[r] + "/packages/administrative";
		std::vector<AdminEntry> entries;
		DIR* dir = opendir(admin.c_str());
		if (dir == NULL)
			continue;
		while (dirent* entry = readdir(dir)) {
			struct stat st;
			std::string path = admin + "/" + entry->d_name;
			if (lstat(path.c_str(), &st) == 0)
				entries.push_back(AdminEntry(entry->d_name, (long long)st.st_mtime));
		}
		closedir(dir);

		std::string which;
		TransactionState state = ClassifyTransactions(entries, bootTime,
			!teams.packageTools.empty(), &which);
		std::string path = admin + "/" + which;
		switch (state) {
			case kNoTransaction:
				break;
			case kTransactionBusy:
				items.push_back(CheckItem(kFail,
					TF("Another package change is in progress (%1 is "
						"running).", Join(teams.packageTools)),
					T("Wait until it has finished, then try again.")));
				return;
			case kTransactionThisBoot:
				items.push_back(CheckItem(kFail,
					TF("An earlier package change was not finished: %1",
						path),
					T("Restart the computer first: package_daemon completes "
						"or drops the change while starting up. Until then a "
						"new install fails or waits behind it.")));
				break;
			case kTransactionLeftover:
				items.push_back(CheckItem(kWarn,
					TF("A leftover of an interrupted install is still there: "
						"%1", path),
					T("It usually does no harm. R AppMarket's System check "
						"(renku-doctor --fix) can move it out of the way.")));
				break;
		}
	}
	if (!teams.packageTools.empty()) {
		items.push_back(CheckItem(kWarn,
			TF("%1 is changing packages right now.", Join(teams.packageTools)),
			T("Wait until it has finished: two package changes at once can "
				"fail.")));
	}
}


// --- free space --------------------------------------------------------------

struct Volume {
	dev_t device;
	std::string label;
	long long freeBytes;

	Volume() : device(-1), freeBytes(0) {}
};


bool
VolumeOf(const std::string& path, Volume& volume)
{
	// /boot/system and ~/config are packagefs mounts, which report no free
	// space: the packages and their downloads land on the volume beneath,
	// so go up until a real one answers.
	std::string current = path;
	for (int depth = 0; depth < 8 && !current.empty(); depth++) {
		dev_t device = dev_for_path(current.c_str());
		fs_info info;
		if (device >= 0 && fs_stat_dev(device, &info) == 0
			&& strcmp(info.fsh_name, "packagefs") != 0) {
			volume.device = device;
			volume.freeBytes = (long long)info.free_blocks * info.block_size;
			// The name Tracker shows for it.
			volume.label = std::string("\"") + info.volume_name + "\"";
			return true;
		}
		size_t slash = current.rfind('/');
		if (slash == std::string::npos || slash == 0)
			break;
		current.erase(slash);
	}
	return false;
}


// Every writable volume a download could go to, with the folder it is
// mounted at.
std::vector<std::pair<VolumeSpace, std::string> >
WritableVolumes()
{
	std::vector<std::pair<VolumeSpace, std::string> > volumes;
	BVolumeRoster roster;
	BVolume volume;
	while (roster.GetNextVolume(&volume) == B_OK) {
		if (volume.IsReadOnly() || !volume.IsPersistent())
			continue;
		fs_info info;
		if (fs_stat_dev(volume.Device(), &info) != 0
			|| strcmp(info.fsh_name, "packagefs") == 0)
			continue;
		BDirectory root;
		BEntry entry;
		BPath path;
		if (volume.GetRootDirectory(&root) != B_OK
			|| root.GetEntry(&entry) != B_OK || entry.GetPath(&path) != B_OK
			|| access(path.Path(), W_OK) != 0)
			continue;
		volumes.push_back(std::make_pair(VolumeSpace(volume.Device(),
			std::string("\"") + info.volume_name + "\"",
			(long long)info.free_blocks * info.block_size), path.Path()));
	}
	return volumes;
}


// One finding about free space on a volume: need.bytes there (plus the
// margin) against what it has.
void
AddSpaceItem(std::vector<CheckItem>& items, const Volume& volume,
	const SpaceNeed& need)
{
	Level level = SpaceLevel(volume.freeBytes, need.bytes);
	if (level == kOK)
		return;
	long long required = SpaceRequired(need.bytes);
	std::string needed = FormatBytes(required);
	std::string freeText = FormatBytes(volume.freeBytes);
	if (level == kWarn) {
		items.push_back(CheckItem(kWarn,
			TF("Little free space on %1: %2 free, about %3 needed.",
				volume.label, freeText, needed),
			T("It should fit, but the disk will be nearly full "
				"afterwards. Making room first is safer.")));
		return;
	}
	std::string text;
	if (need.download && need.install) {
		text = TF("Not enough free space on %1 for the download and the "
			"install.", volume.label);
	} else if (need.download)
		text = TF("Not enough free space on %1 for the download.", volume.label);
	else
		text = TF("Not enough free space on %1 for the install.", volume.label);
	text += Gap() + TF("About %1 is needed (a safety margin included), and %2 "
		"is free: %3 short.", needed, freeText,
		FormatBytes(required - volume.freeBytes));
	std::string fix = TF("Free at least %1 on %2 (empty the Trash, delete "
		"downloads and packages you no longer need).",
		FormatBytes(required - volume.freeBytes), volume.label);
	if (need.download) {
		fix += Gap() + std::string(T("Or connect or mount another volume with "
			"room: the download then goes there by itself."));
	}
	fix += Gap() + std::string(T("Or make the volume bigger (a larger "
		"partition, or a larger virtual disk in a virtual machine). A full "
		"disk leaves half-written packages behind."));
	items.push_back(CheckItem(kFail, text, fix));
}


// --- the network -------------------------------------------------------------

struct ProbeState {
	std::atomic<bool> done;
	bool answered;
	int status;
	long long length;
	Http::Failure failure;

	ProbeState()
		: done(false), answered(false), status(0), length(-1),
		failure(Http::kFailNone) {}
};


std::shared_ptr<ProbeState>
StartProbe(const std::string& url)
{
	std::shared_ptr<ProbeState> state(new ProbeState);
	std::thread([state, url]() {
		std::string error;
		state->answered = Http::Head(url, kProbeTimeout, state->status,
			state->length, state->failure, error);
		state->done = true;
	}).detach();
	return state;
}


// Waits for the probes until the deadline; those still out count as
// timed out (their threads finish on their own).
void
WaitForProbes(const std::vector<std::shared_ptr<ProbeState> >& probes)
{
	bigtime_t end = system_time() + kProbeDeadline;
	for (;;) {
		bool all = true;
		for (size_t i = 0; i < probes.size() && all; i++)
			all = probes[i]->done;
		if (all || system_time() >= end)
			return;
		snooze(100000);
	}
}


ProbeOutcome
OutcomeOf(const ProbeState& state)
{
	if (!state.done)
		return kProbeTimedOut;
	if (state.answered)
		return kProbeAnswered;
	switch (state.failure) {
		case Http::kFailName: return kProbeNameNotFound;
		case Http::kFailUnreachable: return kProbeUnreachable;
		case Http::kFailRefused: return kProbeRefused;
		case Http::kFailTimeout: return kProbeTimedOut;
		case Http::kFailCertificate: return kProbeCertificate;
		case Http::kFailSecure: return kProbeSecureFailed;
		default: return kProbeBadAnswer;
	}
}


// What is wrong, as a sentence about the host.
std::string
ReasonText(Reachability reachability, const std::string& host, int status,
	const std::string& url)
{
	char number[16];
	switch (reachability) {
		case kNameFailed:
			return TF("%1 cannot be found: its name does not resolve (DNS).",
				host);
		case kNoNameserver:
			return TF("%1 cannot be found: no DNS server is set.", host);
		case kNoRoute:
			return TF("%1 cannot be reached: there is no route to it.", host);
		case kConnectionRefused:
			return TF("%1 refused the connection.", host);
		case kNoAnswer:
			snprintf(number, sizeof(number), "%d", (int)(kProbeTimeout / 1000000));
			return TF("%1 did not answer within %2 seconds.", host, number);
		case kCertificateProblem:
			return TF("The certificate of %1 is not accepted.", host);
		case kSecureConnectionFailed:
			return TF("The secure connection to %1 failed.", host);
		case kServerError:
			snprintf(number, sizeof(number), "%d", status);
			return TF("%1 answered with a server error (%2).", host, number);
		case kNotThere:
			return TF("%1 answers, but has no repository data at %2.", host, url);
		case kOddAnswer:
		default:
			return TF("%1 did not answer properly.", host);
	}
}


std::string
FixText(Reachability reachability)
{
	switch (reachability) {
		case kNameFailed:
			return T("The network is up, but names do not resolve. Check the "
				"DNS servers in Network preferences, or reconnect so they are "
				"set again.");
		case kNoNameserver:
			return T("Set a DNS server in Network preferences, or reconnect "
				"so DHCP sets one.");
		case kNoRoute:
			return T("Check the connection (cable or Wi-Fi) and the gateway "
				"in Network preferences.");
		case kConnectionRefused:
		case kNoAnswer:
			return T("The server may be down, or a firewall or proxy blocks "
				"it. Try again later.");
		case kCertificateProblem:
			return T("Check the date and time in Time preferences: a wrong "
				"clock is the usual cause.");
		case kServerError:
			return T("The trouble is on the server's side. Try again later.");
		case kNotThere:
			return T("The repository's address may be wrong or out of date: "
				"check it with \"pkgman list-repos\".");
		case kSecureConnectionFailed:
		case kOddAnswer:
		default:
			return T("Try again later. If it keeps happening, something on "
				"the way interferes with the connection.");
	}
}


enum TargetKind {
	kTargetDownload,	// what the user typed: must answer
	kTargetRepository,	// a configured pkgman repository
	kTargetSignedList	// pkgman.rainygirl.com's signed SHA256SUMS
};

struct Target {
	TargetKind kind;
	std::string url;
	std::string name;		// repository name
	bool requireFound;
	std::shared_ptr<ProbeState> probe;
};


struct Repository {
	std::string name;
	std::string baseUrl;
};


std::vector<Repository>
ConfiguredRepositories()
{
	std::vector<Repository> repositories;
	std::set<std::string> names;
	// The user's own configs come first and win over the system's.
	directory_which places[2] = {
		B_USER_SETTINGS_DIRECTORY, B_SYSTEM_SETTINGS_DIRECTORY
	};
	for (int p = 0; p < 2; p++) {
		std::string dirPath = Directory(places[p], "package-repositories", "");
		if (dirPath.empty())
			continue;
		DIR* dir = opendir(dirPath.c_str());
		if (dir == NULL)
			continue;
		while (dirent* entry = readdir(dir)) {
			std::string name = entry->d_name;
			if (name == "." || name == ".." || !names.insert(name).second)
				continue;
			std::string baseUrl = RepositoryBaseUrl(
				ReadText(dirPath + "/" + name));
			if (baseUrl.empty())
				continue;
			Repository repository;
			repository.name = name;
			repository.baseUrl = baseUrl;
			repositories.push_back(repository);
		}
		closedir(dir);
	}
	return repositories;
}


void
CheckNetwork(const SystemCheckRequest& request, std::vector<CheckItem>& items)
{
	std::vector<Repository> repositories = ConfiguredRepositories();
	if (!request.download && repositories.empty())
		return;

	std::string ifconfig;
	RunCommand("ifconfig", &ifconfig);
	bool haveAddress = HasNetworkAddress(ifconfig);
	bool haveNameserver = !Nameservers(ReadText(Directory(
		B_SYSTEM_SETTINGS_DIRECTORY, "network/resolv.conf",
		"/boot/system/settings/network/resolv.conf"))).empty();

	if (!haveAddress) {
		if (request.download) {
			items.push_back(CheckItem(kFail,
				T("This computer is not connected to a network, so the "
					"package cannot be downloaded."),
				T("Connect in Network preferences (or join a Wi-Fi network), "
					"then try again.")));
		} else {
			items.push_back(CheckItem(kWarn,
				T("This computer is not connected to a network, so pkgman "
					"cannot download anything the package needs."),
				T("A package that needs nothing new still installs. "
					"Otherwise connect in Network preferences first.")));
		}
		return;
	}

	std::vector<Target> targets;
	if (request.download && !request.probeUrl.empty()) {
		Target target;
		target.kind = kTargetDownload;
		target.url = request.probeUrl;
		target.requireFound = false;
		targets.push_back(target);
	}
	for (size_t i = 0; i < repositories.size(); i++) {
		Target target;
		target.kind = kTargetRepository;
		target.url = repositories[i].baseUrl + "/repo.sha256";
		target.name = repositories[i].name;
		target.requireFound = true;
		targets.push_back(target);
	}
	{
		std::string primary = PrimaryArchitecture();
		Target target;
		target.kind = kTargetSignedList;
		target.url = SignedRepositoryUrl(SignedRepositoryFor(primary, primary))
			+ "/SHA256SUMS";
		target.requireFound = false;
		targets.push_back(target);
	}

	std::vector<std::shared_ptr<ProbeState> > probes;
	std::map<std::string, std::shared_ptr<ProbeState> > byUrl;
	for (size_t i = 0; i < targets.size(); i++) {
		std::shared_ptr<ProbeState>& probe = byUrl[targets[i].url];
		if (!probe) {
			probe = StartProbe(targets[i].url);
			probes.push_back(probe);
		}
		targets[i].probe = probe;
	}
	WaitForProbes(probes);

	// One finding per host and kind of use, the first problem standing for
	// the rest (they share the cause).
	std::vector<std::string> hosts;
	std::map<std::string, std::vector<const Target*> > failing;
	std::map<std::string, Reachability> reason;
	std::map<std::string, std::string> reasonUrl;
	std::map<std::string, int> reasonStatus;
	for (size_t i = 0; i < targets.size(); i++) {
		const Target& target = targets[i];
		const ProbeState& state = *target.probe;
		Reachability reachability = ClassifyProbe(OutcomeOf(state),
			state.status, target.requireFound, haveAddress, haveNameserver);
		if (reachability == kReachable)
			continue;
		std::string host = UrlHost(target.url);
		if (failing.find(host) == failing.end()) {
			hosts.push_back(host);
			reason[host] = reachability;
			reasonUrl[host] = target.url;
			reasonStatus[host] = state.status;
		}
		failing[host].push_back(&target);
	}

	for (size_t h = 0; h < hosts.size(); h++) {
		const std::string& host = hosts[h];
		const std::vector<const Target*>& uses = failing[host];
		Level level = kWarn;
		std::vector<std::string> repositoryNames;
		bool download = false, signedList = false;
		for (size_t i = 0; i < uses.size(); i++) {
			if (uses[i]->kind == kTargetDownload) {
				download = true;
				level = kFail;
			} else if (uses[i]->kind == kTargetSignedList)
				signedList = true;
			else
				repositoryNames.push_back("\"" + uses[i]->name + "\"");
		}
		// Japanese puts no space between sentences.
		const char* space = strcmp(CurrentLanguage(), "ja") == 0 ? "" : " ";
		std::string text = ReasonText(reason[host], host, reasonStatus[host],
			reasonUrl[host]);
		if (download)
			text += space + std::string(T("The package cannot be downloaded."));
		if (!repositoryNames.empty()) {
			text += space + TF("pkgman cannot download from the repository %1 "
				"now.", Join(repositoryNames));
		}
		if (signedList) {
			text += space + std::string(T("The signed repository's list cannot "
				"be checked, so its packages count as unsigned."));
		}
		items.push_back(CheckItem(level, text, FixText(reason[host])));
	}
}

} // namespace


std::vector<CheckItem>
CheckFreeSpace(long long bytes, const std::vector<std::string>& paths)
{
	std::vector<CheckItem> items;
	std::set<dev_t> seen;
	for (size_t i = 0; i < paths.size(); i++) {
		Volume volume;
		if (!VolumeOf(paths[i], volume) || !seen.insert(volume.device).second)
			continue;
		SpaceNeed need;
		need.device = volume.device;
		need.bytes = bytes;
		need.install = true;
		AddSpaceItem(items, volume, need);
	}
	return items;
}


std::vector<CheckItem>
CheckDownloadSpace(long long downloadBytes, long long installBytes,
	std::string& downloadDirectory, bool* moved, std::string* movedTo)
{
	*moved = false;
	std::vector<CheckItem> items;
	std::map<long long, Volume> known;
	std::vector<long long> targets;
	InstallTarget where[2] = { kInstallSystem, kInstallHome };
	for (int w = 0; w < 2; w++) {
		Volume volume;
		if (VolumeOf(InstallRoot(where[w]), volume)) {
			known[volume.device] = volume;
			targets.push_back(volume.device);
		}
	}
	Volume download;
	long long downloadDevice = -1;
	if (VolumeOf(downloadDirectory, download)) {
		known[download.device] = download;
		downloadDevice = download.device;
	}

	std::vector<SpaceNeed> needs = SpaceNeeds(downloadDevice, targets,
		downloadBytes, installBytes);
	// The download does not fit where it would go: another volume?
	std::vector<std::pair<VolumeSpace, std::string> > volumes
		= WritableVolumes();
	std::vector<VolumeSpace> spaces;
	for (size_t i = 0; i < volumes.size(); i++)
		spaces.push_back(volumes[i].first);
	for (size_t i = 0; i < needs.size(); i++) {
		if (!needs[i].download
			|| SpaceLevel(known[needs[i].device].freeBytes, needs[i].bytes)
				!= kFail)
			continue;
		// Only worth it when the install fits once the download is gone.
		bool installFits = true;
		for (size_t t = 0; t < targets.size(); t++) {
			installFits = installFits && SpaceLevel(
				known[targets[t]].freeBytes, installBytes) != kFail;
		}
		int other = installFits ? AlternativeDownloadVolume(spaces,
			downloadDevice, targets, downloadBytes < 0 ? 0 : downloadBytes)
			: -1;
		if (other < 0)
			break;
		std::string folder = volumes[other].second + "/RInstallWizard downloads";
		mkdir(folder.c_str(), 0755);
		if (access(folder.c_str(), W_OK) != 0)
			break;
		downloadDirectory = folder;
		*moved = true;
		if (movedTo != NULL)
			*movedTo = volumes[other].first.label;
		downloadDevice = volumes[other].first.device;
		Volume volume;
		volume.device = downloadDevice;
		volume.label = volumes[other].first.label;
		volume.freeBytes = volumes[other].first.freeBytes;
		known[downloadDevice] = volume;
		needs = SpaceNeeds(downloadDevice, targets, downloadBytes,
			installBytes);
		break;
	}
	for (size_t i = 0; i < needs.size(); i++)
		AddSpaceItem(items, known[needs[i].device], needs[i]);
	return items;
}


std::vector<CheckItem>
RunSystemCheck(const SystemCheckRequest& request)
{
	std::vector<CheckItem> items;

	if (access("/bin/pkgman", X_OK) != 0) {
		items.push_back(CheckItem(kFail,
			T("pkgman, which does the installing, is missing."),
			T("It is part of the system (the haiku package). Restart; if it "
				"is still missing, the system needs repairing.")));
	}

	Teams teams = RunningTeams();
	if (!teams.packageDaemon) {
		items.push_back(CheckItem(kFail,
			T("package_daemon is not running, so no package can be installed "
				"or removed now."),
			T("Restart the computer. If it is still not running afterwards, "
				"R AppMarket's System check shows why.")));
	}
	CheckTransactions(teams, items);

	std::vector<std::string> paths;
	paths.push_back(InstallRoot(kInstallSystem));
	paths.push_back(InstallRoot(kInstallHome));
	long long bytes = request.packageBytes;
	if (request.download) {
		paths.push_back(request.downloadDirectory);
		// The download, and pkgman's copy of it.
		bytes *= 2;
	}
	std::vector<CheckItem> space = CheckFreeSpace(bytes, paths);
	items.insert(items.end(), space.begin(), space.end());

	if (request.download) {
		if (access(request.downloadDirectory.c_str(), W_OK) != 0) {
			items.push_back(CheckItem(kFail,
				TF("Downloads cannot be saved in %1.", request.downloadDirectory),
				T("The folder is not writable, or the disk is read-only.")));
		}
		if (access(kCABundle, R_OK) != 0) {
			items.push_back(CheckItem(kFail,
				TF("The list of trusted certificates (%1) is missing, so no "
					"secure download can be checked.", kCABundle),
				T("Reinstall the ca_root_certificates package.")));
		}
	}

	time_t now = time(NULL);
	if (ClockLooksWrong((long long)now)) {
		char date[32];
		struct tm local;
		localtime_r(&now, &local);
		strftime(date, sizeof(date), "%Y-%m-%d", &local);
		items.push_back(CheckItem(kWarn, TF("The clock says %1.", date),
			T("Secure connections fail while the date is wrong. Set it in "
				"Time preferences.")));
	}

	CheckNetwork(request, items);
	return items;
}


std::vector<CheckItem>
CheckPlanDownloads(const std::vector<std::string>& planLines,
	InstallTarget target, long long localBytes, std::string& summary)
{
	summary.clear();
	std::vector<Download> downloads = PlanDownloads(planLines);
	if (downloads.empty())
		return CheckFreeSpace(localBytes,
			std::vector<std::string>(1, InstallRoot(target)));

	std::map<std::string, std::string> bases;
	std::vector<Repository> repositories = ConfiguredRepositories();
	for (size_t i = 0; i < repositories.size(); i++)
		bases[repositories[i].name] = repositories[i].baseUrl;

	// One thread per package; each tries the file names in turn.
	std::string primary = PrimaryArchitecture();
	std::vector<std::string> secondary = SecondaryArchitectures();
	std::vector<std::shared_ptr<ProbeState> > probes;
	const size_t kMaxAsked = 40;
	for (size_t i = 0; i < downloads.size() && i < kMaxAsked; i++) {
		std::map<std::string, std::string>::const_iterator base
			= bases.find(downloads[i].repository);
		std::shared_ptr<ProbeState> state(new ProbeState);
		probes.push_back(state);
		if (base == bases.end()) {
			state->done = true;
			continue;
		}
		std::vector<std::string> names = DownloadFileNames(downloads[i],
			primary, secondary);
		std::string packagesUrl = base->second + "/packages/";
		std::thread([state, names, packagesUrl]() {
			for (size_t n = 0; n < names.size(); n++) {
				int status = 0;
				long long length = -1;
				Http::Failure failure;
				std::string error;
				if (!Http::Head(packagesUrl + names[n], kProbeTimeout, status,
						length, failure, error))
					break;
				if (status == 200 && length >= 0) {
					state->length = length;
					state->answered = true;
					break;
				}
			}
			state->done = true;
		}).detach();
	}
	WaitForProbes(probes);

	long long total = 0;
	int unknown = (int)(downloads.size() - probes.size());
	for (size_t i = 0; i < probes.size(); i++) {
		if (probes[i]->done && probes[i]->answered)
			total += probes[i]->length;
		else
			unknown++;
	}
	char count[16];
	snprintf(count, sizeof(count), "%d", (int)downloads.size());
	summary = TF("Packages pkgman will download from the repositories: %1 "
		"(%2).", count, FormatBytes(total));
	if (unknown > 0) {
		char missing[16];
		snprintf(missing, sizeof(missing), "%d", unknown);
		summary += " " + TF("Size not known for %1 of them.", missing);
		// Guess those as large as the average of the known ones, at least
		// 10 MiB each.
		int known = (int)downloads.size() - unknown;
		long long guess = known > 0 ? total / known : 0;
		if (guess < 10LL * 1024 * 1024)
			guess = 10LL * 1024 * 1024;
		total += guess * unknown;
	}
	return CheckFreeSpace(total + localBytes,
		std::vector<std::string>(1, InstallRoot(target)));
}


namespace {

// "hrev60072_221 (r1~beta6_hrev60072_221-1)", or the version alone.
std::string
SystemVersionText(const std::string& version)
{
	std::string hrev = HrevOf(version);
	return hrev.empty() ? version : hrev + " (" + version + ")";
}

} // namespace


std::vector<CheckItem>
CheckCompatibility(const PackageInfo& info)
{
	std::vector<CheckItem> items;
	std::string primary = PrimaryArchitecture();
	std::vector<std::string> secondary = SecondaryArchitectures();
	switch (FitArchitecture(info.architecture, primary, secondary)) {
		case kArchitectureFits:
			break;
		case kArchitectureSource:
			items.push_back(CheckItem(kFail,
				T("This is a source package: it holds source code, not a "
					"program."),
				T("Install the package of the program itself (the one "
					"without _source in its name).")));
			return items;
		case kArchitectureNeedsSecondary:
			items.push_back(CheckItem(kFail,
				TF("This package is built for %1, a secondary architecture "
					"this system does not have.", info.architecture),
				TF("It needs a 32-bit gcc2 hybrid system with the x86 "
					"secondary architecture (haiku_x86). Look for the "
					"package made for %1.", primary)));
			return items;
		case kArchitectureOther:
			items.push_back(CheckItem(kFail,
				TF("This package is for %1, and this system is %2.",
					info.architecture, primary),
				TF("Programs are built for one kind of processor. Look for "
					"the package made for %1 (its file name ends in -%1.hpkg "
					"or -any.hpkg).", primary)));
			return items;
	}

	for (size_t i = 0; i < info.requirements.size(); i++) {
		Requirement requirement;
		if (!ParseRequirement(info.requirements[i], requirement)
			|| !IsSystemRequirement(requirement.name))
			continue;
		std::string installed = InstalledVersion(requirement.name,
			kInstallSystem);
		SystemFit fit = FitSystem(requirement, installed);
		std::string wanted = requirement.name + " " + requirement.op + " "
			+ requirement.version;
		std::string have = SystemVersionText(installed);
		switch (fit) {
			case kSystemFits:
				break;
			case kSystemNotInstalled:
				// "haiku" not found means the check could not read the
				// system, not that it is missing.
				if (requirement.name == "haiku")
					break;
				items.push_back(CheckItem(kFail,
					TF("%1 needs %2, which this system does not have.",
						info.name, requirement.name),
					TF("It is made for another kind of Haiku system. Look "
						"for the package made for %1.", primary)));
				break;
			case kSystemExactBuild:
				items.push_back(CheckItem(kFail,
					TF("%1 is built for one particular system build, %2 (it "
						"requires %3).", info.name,
						SystemVersionText(requirement.version), wanted)
					+ Gap() + TF("This system is %1.", have),
					T("Drivers and other parts of the system like this one "
						"work only on the build they were made for; on "
						"another one the computer may not even start. Get "
						"the version of the package made for this build (ask "
						"its author, or look where it came from), or update "
						"the system to that build if it is offered for this "
						"computer.")));
				break;
			case kSystemTooOld:
				items.push_back(CheckItem(kFail,
					TF("%1 needs a newer system: it requires %2.", info.name,
						wanted) + Gap() + TF("This system is %1.", have),
					T("Update the system first (SoftwareUpdater, or \"pkgman "
						"full-sync\" in Terminal), restart, then try again.")));
				break;
			case kSystemTooNew:
			case kSystemExcluded:
				items.push_back(CheckItem(kFail,
					TF("%1 does not work with this system build: it requires "
						"%2.", info.name, wanted)
					+ Gap() + TF("This system is %1.", have),
					T("Look for a newer version of the package, made for "
						"this system.")));
				break;
		}
	}
	return items;
}


bool
FindRepositoryVersion(const std::string& name, std::string& version,
	std::string& repository)
{
	int status = -1;
	std::string output = PlanInstall(std::vector<std::string>(1, name),
		kInstallSystem, LogFunc(), status);
	PlanReport report = EvaluatePlan(output, status,
		std::vector<std::string>(1, name));
	if (report.verdict != kPlanGo)
		return false;
	std::vector<Download> downloads = PlanDownloads(report.changes);
	for (size_t i = 0; i < downloads.size(); i++) {
		if (downloads[i].name == name) {
			version = downloads[i].version;
			repository = downloads[i].repository;
			return true;
		}
	}
	return false;
}
