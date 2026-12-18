#include "Jobs.h"
#include "Strings.h"

#include "Common.h"
#include "Crypto.h"
#include "FontMeasure.h"
#include "GitHub.h"
#include "HttpClient.h"
#include "Resume.h"
#include "Safety.h"
#include "SystemCheck.h"

#include <Alert.h>
#include <FindDirectory.h>
#include <Message.h>
#include <OS.h>
#include <Path.h>
#include <Directory.h>
#include <Screen.h>
#include <TextView.h>

#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include <map>
#include <set>
#include <thread>

namespace {

class Reporter {
public:
	explicit Reporter(const BMessenger& window) : fWindow(window) {}

	void Log(const std::string& text) const
	{
		BMessage message(kMsgLog);
		message.AddString("text", text.c_str());
		fWindow.SendMessage(&message);
	}

	void Progress(off_t done, off_t total, const std::string& label) const
	{
		BMessage message(kMsgProgress);
		message.AddInt64("done", done);
		message.AddInt64("total", total);
		message.AddString("label", label.c_str());
		fWindow.SendMessage(&message);
	}

	void Finish(bool ok) const
	{
		BMessage message(kMsgJobFinished);
		message.AddBool("ok", ok);
		fWindow.SendMessage(&message);
	}

	LogFunc Logger() const
	{
		Reporter copy = *this;
		return [copy](const std::string& line) { copy.Log(line); };
	}

private:
	BMessenger fWindow;
};


// A BAlert whose text is wrapped here (TextWrap.h), not by its text view:
// wide enough for the longest word (a URL, a path, a SHA-256) up to 60% of
// the screen, so those stay on one line, and a URL that still does not fit
// breaks after a '/' instead of in the middle of a name.
BAlert*
MakeAlert(const std::string& text, const char* button0, const char* button1,
	const char* button2, button_spacing spacing, alert_type type)
{
	FontMeasure measure(*be_plain_font);
	float usual = 300.0f * be_plain_font->Size() / 12.0f;
	float limit = BScreen(B_MAIN_SCREEN_ID).Frame().Width() * 0.6f;
	float width = textwrap::WidestWord(text, measure) + measure("  ");
	if (width < usual)
		width = usual;
	if (width > limit)
		width = limit;
	std::string wrapped = textwrap::WrapText(text, width, measure);
	BAlert* alert = new BAlert(APP_NAME, wrapped.c_str(), button0, button1,
		button2, B_WIDTH_AS_USUAL, spacing, type);
	// Room for the wrapped lines and some: the text view must not wrap them
	// again (kerning, insets).
	alert->TextView()->SetExplicitMinSize(
		BSize(width + measure("MMM"), B_SIZE_UNSET));
	return alert;
}


int32
Ask(const std::string& text, const char* button0, const char* button1,
	const char* button2 = NULL, alert_type type = B_IDEA_ALERT)
{
	BAlert* alert = MakeAlert(text, button0, button1, button2,
		B_OFFSET_SPACING, type);
	alert->SetShortcut(0, B_ESCAPE);
	return alert->Go();
}


void
Tell(const std::string& text, alert_type type = B_INFO_ALERT)
{
	BAlert* alert = MakeAlert(text, T("OK"), NULL, NULL, B_EVEN_SPACING, type);
	alert->Go();
}


std::string
BaseName(const std::string& path)
{
	size_t slash = path.rfind('/');
	return slash == std::string::npos ? path : path.substr(slash + 1);
}


long long
FileSize(const std::string& path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0 ? (long long)st.st_size : 0;
}


// Shows what a system check found, the way R AppMarket's System check does:
// each finding, then what to do about it. Nothing found: one line in the
// log (none when quiet). Warnings: the user may go on. Problems: the install
// is not started. True when it may go ahead.
bool
ConfirmChecks(const Reporter& reporter, const std::vector<CheckItem>& items,
	bool quiet)
{
	if (items.empty()) {
		if (!quiet)
			reporter.Log(T("System check: no problems found."));
		return true;
	}
	std::string problems, warnings;
	for (size_t i = 0; i < items.size(); i++) {
		const CheckItem& item = items[i];
		bool fail = item.level == preflight::kFail;
		std::string line = fail ? TF("Problem: %1", item.text)
			: TF("Warning: %1", item.text);
		// A no-break space keeps the arrow with the first word of the fix
		// (a Japanese sentence has no spaces to wrap at).
		std::string fix = "  ->\xC2\xA0" + item.fix;
		reporter.Log(line);
		reporter.Log(fix);
		(fail ? problems : warnings) += line + "\n" + fix + "\n\n";
	}
	reporter.Progress(0, 0, "");
	if (!problems.empty()) {
		reporter.Log(T("Nothing was changed."));
		Tell(TF("The system check found a problem, so the install was not "
			"started:\n\n%1Nothing was changed.", problems + warnings),
			B_STOP_ALERT);
		return false;
	}
	int32 choice = Ask(TF("The system check found something to look at "
		"first:\n\n%1Install anyway?", warnings), T("Cancel"),
		T("Install anyway"), NULL, B_WARNING_ALERT);
	if (choice != 1) {
		reporter.Log(T("Cancelled."));
		return false;
	}
	reporter.Log(T("Going on despite the warnings, as confirmed."));
	return true;
}


bool
RunPreflight(const Reporter& reporter, const SystemCheckRequest& request)
{
	reporter.Progress(0, -1, T("Checking the system ..."));
	reporter.Log(T("Checking the system ..."));
	std::vector<CheckItem> items = RunSystemCheck(request);
	reporter.Progress(0, 0, "");
	return ConfirmChecks(reporter, items, false);
}


// A package file to install and where it came from.
struct Candidate {
	std::string path;
	// The https address it was downloaded from; empty for a file on disk.
	std::string source;
	// The release's checksum file and the SHA-256 it gives for this file
	// (empty when the release publishes none, or none for this file).
	std::string checksumName;
	std::string expectedSha256;
	// Made on this computer a moment ago (the make-package window).
	bool madeHere = false;
};


enum Trust {
	kTrustSignedRepository,
	kTrustReleaseChecksum,
	kTrustMadeHere,
	kTrustNone
};


struct CheckedPackage {
	PackageInfo info;
	Candidate candidate;
	std::string sha256;
	Trust trust = kTrustNone;
	// Why it is (or is not) trusted, one line.
	std::string verdict;
	// Already installed in this version: where.
	bool installed = false;
	InstallTarget installedIn = kInstallSystem;
};


// The signed SHA256SUMS of one pkgman.rainygirl.com repository.
struct SignedList {
	bool ok = false;
	safeops::SignedSums sums;
	int key = -1;				// 0 the signing key, 1 the backup
	std::string problem;		// why it could not be had
};


SignedList
FetchSignedList(const std::string& repository)
{
	SignedList list;
	std::string base = SignedRepositoryUrl(repository);
	std::string texts[2];
	const char* names[2] = { "/SHA256SUMS", "/SHA256SUMS.sig" };
	for (int i = 0; i < 2; i++) {
		int status = 0;
		std::string error;
		if (!Http::GetString(base + names[i], std::vector<std::string>(),
				texts[i], status, error)) {
			list.problem = error;
			return list;
		}
		if (status != 200) {
			char code[16];
			snprintf(code, sizeof(code), "%d", status);
			list.problem = TF("The server answered %1.", code);
			return list;
		}
	}
	list.key = VerifySignedList(texts[0], texts[1]);
	if (list.key < 0) {
		list.problem = T("Its signature does not check out.");
		return list;
	}
	list.ok = safeops::ParseSha256Sums(texts[0], &list.sums);
	if (!list.ok)
		list.problem = T("Its signature does not check out.");
	return list;
}


const char*
LocationName(InstallTarget target)
{
	return target == kInstallHome ? T("only for you") : T("for everyone");
}


std::string
JoinRequirements(const std::vector<std::string>& requirements)
{
	static const size_t kMaxShown = 8;
	std::string text;
	for (size_t i = 0; i < requirements.size() && i < kMaxShown; i++)
		text += (i > 0 ? ", " : "") + requirements[i];
	if (requirements.size() > kMaxShown) {
		char more[32];
		snprintf(more, sizeof(more), " (+%d)", (int)(requirements.size() - kMaxShown));
		text += more;
	}
	return text;
}


// What the confirmation shows of one package.
std::string
DescribePackage(const CheckedPackage& package)
{
	const PackageInfo& info = package.info;
	std::string text = info.name + " " + info.version;
	if (!info.summary.empty())
		text += "\n" + info.summary;
	text += "\n" + TF("Architecture: %1", info.architecture.empty()
		? std::string("?") : info.architecture);
	text += "\n" + TF("Vendor: %1", info.vendor.empty()
		? (info.packager.empty() ? std::string("?") : info.packager)
		: info.vendor);
	if (!info.requirements.empty())
		text += "\n" + TF("Requires: %1", JoinRequirements(info.requirements));
	text += "\n" + TF("From: %1", package.candidate.source.empty()
		? package.candidate.path : package.candidate.source);
	text += "\nSHA-256: " + package.sha256;
	text += "\n" + package.verdict + "\n";
	return text;
}


void
LogDetails(const Reporter& reporter, const CheckedPackage& package)
{
	std::string text = DescribePackage(package);
	size_t pos = 0;
	while (pos < text.size()) {
		size_t end = text.find('\n', pos);
		if (end == std::string::npos)
			end = text.size();
		if (end > pos)
			reporter.Log((pos == 0 ? "" : "  ") + text.substr(pos, end - pos));
		pos = end + 1;
	}
}


bool CheckPlan(const Reporter& reporter, const std::vector<std::string>& paths,
	const std::vector<std::string>& names, InstallTarget target,
	bool* nothingToDo, std::vector<std::string>* changes);


// Installs a package by name from the configured repositories, the way
// pkgman finds it: asks who gets it, checks pkgman's plan and the space,
// installs. True when it was installed.
bool
InstallFromRepository(const Reporter& reporter, const std::string& name,
	const std::string& version, const std::string& repository)
{
	std::string what = name + " " + version + "\n" + TF("From: %1",
		repository) + "\n";
	int32 choice = Ask(TF("Install this?\n\n%1\nWho should get it?", what),
		T("Cancel"), T("Only me"), T("Everyone"));
	if (choice != 1 && choice != 2) {
		reporter.Log(T("Cancelled."));
		return false;
	}
	InstallTarget target = choice == 1 ? kInstallHome : kInstallSystem;
	std::vector<std::string> names(1, name);
	bool nothingToDo = false;
	std::vector<std::string> changes;
	if (!CheckPlan(reporter, names, names, target, &nothingToDo, &changes))
		return false;
	if (nothingToDo)
		return true;
	reporter.Progress(0, -1, T("Checking the system ..."));
	std::string summary;
	std::vector<CheckItem> items = CheckPlanDownloads(changes, target, 0,
		summary);
	if (!summary.empty())
		reporter.Log(summary);
	reporter.Progress(0, 0, "");
	if (!ConfirmChecks(reporter, items, true))
		return false;
	reporter.Progress(0, -1, T("Installing ..."));
	std::string error;
	if (!InstallPackages(names, target, reporter.Logger(), error)) {
		reporter.Log(error);
		reporter.Progress(0, 0, "");
		Tell(error, B_STOP_ALERT);
		return false;
	}
	reporter.Progress(0, 0, "");
	reporter.Log(T("Installed."));
	Tell(TF("Installed %1.", name + " " + version));
	return true;
}


// Whether the package can run on this system (its architecture, and what
// it requires of the system build). If not, says why and what to do; when
// a configured repository has a version of it that fits, offers that one
// (*replaced when it was installed).
bool
CheckCompatible(const Reporter& reporter, const PackageInfo& info,
	bool* replaced)
{
	std::vector<CheckItem> items = CheckCompatibility(info);
	if (items.empty())
		return true;
	std::string text;
	for (size_t i = 0; i < items.size(); i++) {
		reporter.Log(TF("Problem: %1", items[i].text));
		reporter.Log("  ->\xC2\xA0" + items[i].fix);
		text += items[i].text + "\n\n" + items[i].fix + "\n\n";
	}
	text = TF("%1 cannot be installed here.\n\n%2", info.name + " "
		+ info.version, text);

	// pkgman picks only what fits this system: does a repository have it?
	std::string version, repository;
	reporter.Progress(0, -1, TF("Looking for a version of %1 made for this "
		"system ...", info.name));
	bool found = FindRepositoryVersion(info.name, version, repository)
		&& version != info.version;
	reporter.Progress(0, 0, "");
	if (!found) {
		reporter.Log(TF("No configured repository has a version of %1 for "
			"this system.", info.name));
		reporter.Log(T("Nothing was changed."));
		Tell(text + T("Nothing was changed."), B_STOP_ALERT);
		return false;
	}
	reporter.Log(TF("The repository %1 has %2, made for this system.",
		repository, info.name + " " + version));
	int32 choice = Ask(text + TF("The repository %1 has %2, made for this "
		"system. Install that one instead?", repository, info.name + " "
		+ version), T("Cancel"), T("Install that one"), NULL,
		B_WARNING_ALERT);
	if (choice != 1) {
		reporter.Log(T("Cancelled."));
		return false;
	}
	if (replaced != NULL)
		*replaced = InstallFromRepository(reporter, info.name, version,
			repository);
	return false;
}


// Reads, checks and describes one package. False (after telling the user)
// when it cannot or must not be installed; *replaced when a version from a
// repository was installed in its place.
bool
CheckPackage(const Reporter& reporter, const Candidate& candidate,
	std::map<std::string, SignedList>& lists, CheckedPackage& package,
	bool* replaced)
{
	package = CheckedPackage();
	package.candidate = candidate;
	std::string error;
	if (!ReadPackageInfo(candidate.path, package.info, error)) {
		reporter.Log(error);
		Tell(error, B_STOP_ALERT);
		return false;
	}
	const PackageInfo& info = package.info;
	if (!CheckCompatible(reporter, info, replaced))
		return false;
	package.sha256 = Sha256OfFile(candidate.path);
	if (package.sha256.empty()) {
		error = TF("%1 is not a package Haiku can read.",
			BaseName(candidate.path));
		reporter.Log(error);
		Tell(error, B_STOP_ALERT);
		return false;
	}

	if (candidate.madeHere) {
		package.trust = kTrustMadeHere;
		package.verdict = T("Made on this computer just now.");
		LogDetails(reporter, package);
		return true;
	}

	// pkgman.rainygirl.com's signed list first: it vouches for the file
	// whoever handed it over.
	PackageAttributes attributes;
	attributes.name = info.name;
	attributes.version = info.version;
	attributes.architecture = info.architecture;
	std::string repository = SignedRepositoryFor(info.architecture,
		PrimaryArchitecture());
	if (lists.find(repository) == lists.end()) {
		reporter.Progress(0, -1, T("Checking the signed repository ..."));
		lists[repository] = FetchSignedList(repository);
	}
	const SignedList& list = lists[repository];
	if (list.ok && IsListedInSignedSums(list.sums, attributes,
			BaseName(candidate.path), package.sha256)) {
		package.trust = kTrustSignedRepository;
		package.verdict = TF("Matches the signed repository (%1).",
			SignedRepositoryUrl(repository));
		if (list.key == 1)
			package.verdict += " " + std::string(T("(Signed with the backup key.)"));
		LogDetails(reporter, package);
		return true;
	}

	// Then the release's own checksum.
	if (!candidate.expectedSha256.empty()) {
		if (candidate.expectedSha256 != package.sha256) {
			std::string text = TF("%1 does not match the checksum its release "
				"publishes, so it was not installed: it may have been changed "
				"or damaged on the way.\n\nThe release says: %2\nThe download "
				"is: %3", BaseName(candidate.path), candidate.expectedSha256,
				package.sha256);
			reporter.Log(text);
			Tell(text, B_STOP_ALERT);
			return false;
		}
		package.trust = kTrustReleaseChecksum;
		package.verdict = TF("Matches the checksum published with the release "
			"(%1).", candidate.checksumName);
		LogDetails(reporter, package);
		return true;
	}

	package.trust = kTrustNone;
	package.verdict = T("Not from a signed source.");
	if (!candidate.checksumName.empty()) {
		package.verdict += " " + TF("%1 has no checksum for this file.",
			candidate.checksumName);
	}
	if (!list.ok) {
		package.verdict += " " + TF("Could not check the signed repository: %1",
			list.problem);
	}
	LogDetails(reporter, package);
	return true;
}


// Runs pkgman's plan and says what is wrong with it, if anything. True when
// the install may go ahead; *nothingToDo when pkgman would not change
// anything.
bool
CheckPlan(const Reporter& reporter, const std::vector<std::string>& paths,
	const std::vector<std::string>& names, InstallTarget target,
	bool* nothingToDo, std::vector<std::string>* changes)
{
	*nothingToDo = false;
	reporter.Progress(0, -1, T("Checking what pkgman would change ..."));
	reporter.Log(T("Checking what pkgman would change ..."));
	int status = -1;
	std::string output = PlanInstall(paths, target, reporter.Logger(), status);
	PlanReport report = EvaluatePlan(output, status, names);
	for (size_t i = 0; i < report.changes.size(); i++)
		reporter.Log("  " + report.changes[i]);
	*changes = report.changes;

	std::string details;
	for (size_t i = 0; i < report.details.size() && i < 25; i++)
		details += (i > 0 ? "\n" : "") + report.details[i];
	if (report.details.size() > 25) {
		char more[32];
		snprintf(more, sizeof(more), "\n(+%d)", (int)(report.details.size() - 25));
		details += more;
	}

	std::string text;
	switch (report.verdict) {
		case kPlanGo:
			return true;
		case kPlanNothingToDo:
			reporter.Log(T("pkgman has nothing to do: it is already installed."));
			*nothingToDo = true;
			return true;
		case kPlanRefused:
			text = TF("R InstallWizard stopped this. Besides the package, pkgman "
				"would also make these changes, which can leave the system "
				"unable to start:\n\n%1\n\nNothing was changed.", details);
			break;
		case kPlanDowngrade:
			text = TF("pkgman would replace a newer installed version with this "
				"older one:\n\n%1\n\nNothing was changed.", details);
			break;
		case kPlanProblems:
			text = report.missingRequirements
				? TF("This package needs something that is not installed and "
					"that no repository offers:\n\n%1\n\nNothing was changed.",
					details)
				: TF("pkgman found problems with this package:\n\n%1\n\n"
					"Nothing was changed.", details);
			break;
		case kPlanCrashed:
			text = TF("pkgman crashed before it could work out the changes, so "
				"nothing was changed:\n\n%1", details);
			break;
		case kPlanNoPlan:
			text = TF("pkgman could not work out the changes, so nothing was "
				"changed:\n\n%1", details);
			break;
	}
	reporter.Log(text);
	reporter.Progress(0, 0, "");
	Tell(text, B_STOP_ALERT);
	return false;
}


// Checks, asks, runs the plan, installs, then offers Desktop icons. ask:
// let the user pick system or home (otherwise `target` is used).
bool
InstallFlow(const Reporter& reporter, const std::vector<Candidate>& candidates,
	bool ask, InstallTarget target)
{
	std::vector<CheckedPackage> packages;
	std::map<std::string, SignedList> lists;
	for (size_t i = 0; i < candidates.size(); i++) {
		CheckedPackage package;
		bool replaced = false;
		if (!CheckPackage(reporter, candidates[i], lists, package, &replaced))
			return replaced;
		packages.push_back(package);
	}
	if (packages.empty())
		return false;
	reporter.Progress(0, 0, "");

	// What is installed already: the same version needs no pkgman, and a
	// newer one is not replaced from here.
	bool allInstalled = true;
	for (size_t i = 0; i < packages.size(); i++) {
		CheckedPackage& package = packages[i];
		InstallTarget where[2] = { kInstallSystem, kInstallHome };
		for (int w = 0; w < 2; w++) {
			std::string installed = InstalledVersion(package.info.name, where[w]);
			InstalledRelation relation = CompareInstalled(installed,
				package.info.version);
			if (relation == kInstalledNewer) {
				std::string text = TF("A newer version of %1 is already "
					"installed (%2), so this one (%3) was not installed. "
					"Nothing was changed.", package.info.name,
					installed + ", " + LocationName(where[w]),
					package.info.version);
				reporter.Log(text);
				Tell(text);
				return false;
			}
			if (relation == kInstalledSame && !package.installed) {
				package.installed = true;
				package.installedIn = where[w];
			}
		}
		if (package.installed) {
			reporter.Log(TF("%1 is already installed.", package.info.name + " "
				+ package.info.version) + " (" + LocationName(package.installedIn)
				+ ")");
		} else
			allInstalled = false;
	}

	if (allInstalled) {
		target = packages[0].installedIn;
	} else {
		// Nothing vouches for it: say so, and go on only if told to.
		std::string unvouched;
		for (size_t i = 0; i < packages.size(); i++) {
			const CheckedPackage& package = packages[i];
			if (package.installed || package.trust != kTrustNone)
				continue;
			unvouched += "\n" + package.info.name + " " + package.info.version
				+ "\n" + TF("From: %1", package.candidate.source.empty()
					? package.candidate.path : package.candidate.source)
				+ "\nSHA-256: " + package.sha256 + "\n";
		}
		if (!unvouched.empty()) {
			std::string text = std::string(T("Not from a signed source"))
				+ "\n" + unvouched + "\n"
				+ T("Neither the signed repository at pkgman.rainygirl.com nor "
					"a checksum published with it vouches for this file. "
					"Install it only if you trust where it came from.");
			int32 choice = Ask(text, T("Cancel"), T("Install anyway"), NULL,
				B_WARNING_ALERT);
			if (choice != 1) {
				reporter.Log(T("Cancelled."));
				return false;
			}
			reporter.Log(T("Installing a package from an unsigned source, as "
				"confirmed."));
		}

		if (ask) {
			std::string what;
			for (size_t i = 0; i < packages.size(); i++)
				what += (i > 0 ? "\n" : "") + DescribePackage(packages[i]);
			int32 choice = Ask(TF("Install this?\n\n%1\nWho should get it?",
				what), T("Cancel"), T("Only me"), T("Everyone"));
			if (choice != 1 && choice != 2) {
				reporter.Log(T("Cancelled."));
				return false;
			}
			target = choice == 1 ? kInstallHome : kInstallSystem;
		}

		std::vector<std::string> pending;
		std::vector<std::string> names;
		for (size_t i = 0; i < packages.size(); i++) {
			if (packages[i].installed)
				continue;
			pending.push_back(packages[i].candidate.path);
			names.push_back(packages[i].info.name);
		}

		bool nothingToDo = false;
		std::vector<std::string> changes;
		if (!CheckPlan(reporter, pending, names, target, &nothingToDo,
				&changes))
			return false;
		if (!nothingToDo) {
			// What pkgman downloads besides: does it all fit?
			reporter.Progress(0, -1, T("Checking the system ..."));
			long long localBytes = 0;
			for (size_t i = 0; i < pending.size(); i++)
				localBytes += FileSize(pending[i]);
			std::string summary;
			std::vector<CheckItem> items = CheckPlanDownloads(changes, target,
				localBytes, summary);
			if (!summary.empty())
				reporter.Log(summary);
			reporter.Progress(0, 0, "");
			if (!ConfirmChecks(reporter, items, true))
				return false;

			reporter.Progress(0, -1, T("Installing ..."));
			std::string error;
			if (!InstallPackages(pending, target, reporter.Logger(), error)) {
				reporter.Log(error);
				reporter.Progress(0, 0, "");
				Tell(error, B_STOP_ALERT);
				return false;
			}
			reporter.Log(T("Installed."));
		}
	}

	LaunchList targets;
	std::set<std::string> seen;
	for (size_t i = 0; i < packages.size(); i++) {
		LaunchList list = LaunchTargets(packages[i].info, target);
		for (size_t j = 0; j < list.size(); j++) {
			if (seen.insert(list[j].second).second)
				targets.push_back(list[j]);
		}
	}
	if (targets.empty()) {
		reporter.Log(T("Nothing in it to put on the Desktop."));
		return true;
	}

	std::string names;
	for (size_t i = 0; i < targets.size(); i++)
		names += "  " + targets[i].first + "\n";
	reporter.Progress(0, 0, "");
	std::string question;
	if (allInstalled) {
		question = TF("It is already installed.\n\nAdd an icon to the Desktop "
			"as well?\n\n%1", names);
	} else
		question = TF("Installed.\n\nAdd an icon to the Desktop as well?\n\n%1",
			names);
	int32 choice = Ask(question, T("No"), T("Add to Desktop"));
	if (choice == 1)
		AddDesktopLinks(targets, reporter.Logger());
	return true;
}


std::string
DownloadDirectory()
{
	BPath path;
	if (find_directory(B_USER_CACHE_DIRECTORY, &path, true) != B_OK)
		return "/tmp";
	path.Append("RInstallWizard");
	create_directory(path.Path(), 0755);
	return path.Path();
}

enum DownloadOutcome {
	kDownloaded,
	kDownloadCancelled,		// the user said Cancel after a lost connection
	kDownloadFailed			// error says why
};


// "3.2 MiB of 27 MiB" or "3.2 MiB".
std::string
AmountText(long long have, long long total)
{
	if (total > 0)
		return TF("%1 of %2", preflight::FormatBytes(have),
			preflight::FormatBytes(total));
	return preflight::FormatBytes(have);
}


// Downloads package.url to path. When the network goes away the bytes so
// far are kept: up to resume::kAutomaticTries tries by themselves, with
// growing pauses (each that gains bytes starts the count again), then the
// user is asked whether to try again. Every try asks only for the rest of
// the file when the server can send it.
DownloadOutcome
DownloadPackage(const Reporter& reporter, const RemotePackage& package,
	const std::string& path, long long& bytes, std::string& error)
{
	std::string label = TF("Downloading %1", package.fileName);
	reporter.Log(label + " ...");
	reporter.Progress(0, package.size, label);

	Http::Download download;
	download.url = package.url;
	download.path = path;
	bool retrying = false;
	long long kept = 0;
	download.onStart = [&reporter, &retrying, &kept](long long from) {
		if (!retrying)
			return;
		if (from > 0)
			reporter.Log(TF("Continuing from %1.", preflight::FormatBytes(from)));
		else if (kept > 0) {
			reporter.Log(T("The server cannot continue where the download "
				"stopped, so it starts again from the beginning."));
		}
	};
	off_t lastReport = -1;
	Http::ProgressFunc progress = [&reporter, &label, &lastReport](
			off_t done, off_t total) {
		// Every 256 KB is plenty for a progress bar.
		if (done < lastReport || done - lastReport >= 262144 || done == total) {
			lastReport = done;
			reporter.Progress(done, total, label);
		}
	};

	int quietTries = 0;		// automatic tries since bytes last came in
	int automatic = 0;		// automatic tries since the user was last asked
	for (;;) {
		kept = download.have;
		Http::FetchResult result = Http::Fetch(download, progress, error);
		if (result == Http::kFetchDone) {
			bytes = download.have;
			if (retrying) {
				reporter.Log(TF("Downloaded %1 after the connection came "
					"back; it is checked before it is installed.",
					preflight::FormatBytes(download.have)));
			}
			return kDownloaded;
		}
		if (result == Http::kFetchFailed)
			return kDownloadFailed;

		if (download.have > kept)
			quietTries = 0;
		reporter.Log(TF("The connection was lost after %1: %2",
			AmountText(download.have, download.total), error));
		retrying = true;
		int delay = resume::RetryDelay(++quietTries);
		if (delay > 0) {
			automatic++;
			for (int left = delay; left > 0; left--) {
				char seconds[16];
				snprintf(seconds, sizeof(seconds), "%d", left);
				reporter.Progress(download.have, download.total,
					TF("Connection lost. Trying again in %1 s ...", seconds));
				snooze(1000000);
			}
			char n[16], of[16];
			snprintf(n, sizeof(n), "%d", quietTries);
			snprintf(of, sizeof(of), "%d", resume::kAutomaticTries);
			reporter.Log(TF("Trying again (%1 of %2) ...", n, of));
			lastReport = -1;
			continue;
		}

		std::string text = TF("The network connection was lost while "
			"downloading %1.", package.fileName) + "\n\n";
		if (download.have > 0) {
			text += TF("%1 had arrived and is kept.",
				AmountText(download.have, download.total)) + "\n\n";
		}
		if (automatic > 0) {
			char n[16];
			snprintf(n, sizeof(n), "%d", automatic);
			text += TF("It was tried again %1 times without success.", n)
				+ "\n\n";
		}
		text += T("Check that this computer is on the network (the cable or "
			"Wi-Fi, Network preferences), then choose Retry.");
		if (download.have > 0) {
			text += " ";
			text += download.ranges < 0
				? T("This server cannot continue a download, so it starts "
					"again from the beginning.")
				: T("The download goes on from where it stopped.");
		}
		text += "\n\n" + TF("Details: %1", error);
		reporter.Progress(download.have, download.total,
			T("Connection lost."));
		int32 choice = Ask(text, T("Cancel"), T("Retry"), NULL,
			B_WARNING_ALERT);
		if (choice != 1) {
			unlink(path.c_str());
			reporter.Log(T("Cancelled."));
			return kDownloadCancelled;
		}
		reporter.Log(T("Trying again ..."));
		quietTries = 0;
		automatic = 0;
		lastReport = -1;
	}
}


// A direct link to a package for another architecture: the same place may
// have the one for this computer under the usual name. Asks for each name
// with HEAD; the first that is there replaces the package (after asking).
// False when the user is told it cannot be installed.
bool
CheckDownloadArchitecture(const Reporter& reporter, RemotePackage& package)
{
	std::string architecture
		= preflight::FileNameArchitecture(package.fileName);
	std::string primary = PrimaryArchitecture();
	std::vector<std::string> secondary = SecondaryArchitectures();
	preflight::ArchitectureFit fit = preflight::FitArchitecture(architecture,
		primary, secondary);
	if (fit == preflight::kArchitectureFits)
		return true;
	PackageInfo info;
	info.name = package.fileName;
	info.architecture = architecture;
	std::vector<CheckItem> items = CheckCompatibility(info);
	std::string text;
	for (size_t i = 0; i < items.size(); i++) {
		reporter.Log(TF("Problem: %1", items[i].text));
		reporter.Log("  ->\xC2\xA0" + items[i].fix);
		text += items[i].text + "\n\n" + items[i].fix + "\n\n";
	}
	text = TF("%1 cannot be installed here.\n\n%2", package.fileName, text);

	if (fit != preflight::kArchitectureSource) {
		std::vector<std::string> names = preflight::AlternativeFileNames(
			package.fileName, primary, secondary);
		reporter.Progress(0, -1, T("Looking for the package made for this "
			"computer ..."));
		for (size_t i = 0; i < names.size(); i++) {
			std::string url = preflight::ReplaceFileName(package.url, names[i]);
			int status = 0;
			long long length = -1;
			Http::Failure failure;
			std::string error;
			if (!Http::Head(url, 6000000LL, status, length, failure, error)
				|| status != 200)
				continue;
			reporter.Progress(0, 0, "");
			reporter.Log(TF("Found %1", url));
			int32 choice = Ask(text + TF("The same place has %1, made for "
				"this computer. Download that one instead?", names[i]),
				T("Cancel"), T("Download that one"), NULL, B_WARNING_ALERT);
			if (choice != 1) {
				reporter.Log(T("Cancelled."));
				return false;
			}
			package.fileName = names[i];
			package.url = url;
			package.size = length;
			package.checksumName.clear();
			package.checksumUrl.clear();
			return true;
		}
		reporter.Progress(0, 0, "");
	}
	reporter.Log(T("Nothing was downloaded."));
	Tell(text + T("Nothing was downloaded."), B_STOP_ALERT);
	return false;
}


// Before anything is downloaded: each package must be for this computer,
// and the downloads and pkgman's copies of them must fit, with a margin.
// The sizes come from the release (GitHub gives them) or a HEAD request.
// The download folder moves to another volume when only that makes room.
bool
CheckBeforeDownload(const Reporter& reporter,
	std::vector<RemotePackage>& packages, std::string& directory)
{
	for (size_t i = 0; i < packages.size(); i++) {
		if (!CheckDownloadArchitecture(reporter, packages[i]))
			return false;
	}

	long long bytes = 0;
	bool unknown = false;
	for (size_t i = 0; i < packages.size(); i++) {
		RemotePackage& package = packages[i];
		if (package.size < 0) {
			int status = 0;
			long long length = -1;
			Http::Failure failure;
			std::string error;
			if (Http::Head(package.url, 6000000LL, status, length, failure,
					error) && status == 200 && length >= 0)
				package.size = length;
		}
		if (package.size >= 0)
			bytes += package.size;
		else
			unknown = true;
	}
	if (bytes > 0)
		reporter.Log(TF("Download size: %1.", preflight::FormatBytes(bytes)));
	if (unknown) {
		reporter.Log(T("The size of the download is not known yet; the free "
			"space is checked again once it has arrived."));
	}
	bool moved = false;
	std::string movedTo;
	std::string original = directory;
	std::vector<CheckItem> items = CheckDownloadSpace(bytes, bytes, directory,
		&moved, &movedTo);
	if (moved) {
		reporter.Log(TF("There is not enough room for the download in %1, so "
			"it is saved on %2 instead (and deleted after the install).",
			original, movedTo));
	}
	if (!ConfirmChecks(reporter, items, true)) {
		if (moved)
			rmdir(directory.c_str());
		return false;
	}
	return true;
}

} // namespace


void
StartInstallFiles(const BMessenger& window,
	const std::vector<std::string>& paths)
{
	std::thread([window, paths]() {
		Reporter reporter(window);
		std::vector<Candidate> candidates;
		SystemCheckRequest request;
		for (size_t i = 0; i < paths.size(); i++) {
			// Will it run here at all? Before anything else is looked at.
			PackageInfo info;
			std::string error;
			bool replaced = false;
			if (ReadPackageInfo(paths[i], info, error)
				&& !CheckCompatible(reporter, info, &replaced)) {
				reporter.Progress(0, 0, "");
				reporter.Finish(replaced);
				return;
			}
			Candidate candidate;
			candidate.path = paths[i];
			candidates.push_back(candidate);
			request.packageBytes += FileSize(paths[i]);
		}
		bool ok = RunPreflight(reporter, request)
			&& InstallFlow(reporter, candidates, true, kInstallSystem);
		reporter.Progress(0, 0, "");
		reporter.Finish(ok);
	}).detach();
}


void
StartInstallUrl(const BMessenger& window, const std::string& input)
{
	std::thread([window, input]() {
		Reporter reporter(window);
		std::string directory = DownloadDirectory();
		SystemCheckRequest request;
		request.download = true;
		request.probeUrl = preflight::DownloadProbeUrl(input);
		request.downloadDirectory = directory;
		if (!RunPreflight(reporter, request)) {
			reporter.Finish(false);
			return;
		}

		reporter.Log(TF("Looking up %1 ...", input));
		reporter.Progress(0, -1, T("Asking GitHub ..."));

		std::vector<RemotePackage> packages;
		std::string description;
		std::string error;
		if (!ResolvePackageUrl(input, packages, description, error)) {
			reporter.Log(error);
			reporter.Progress(0, 0, "");
			Tell(error, B_STOP_ALERT);
			reporter.Finish(false);
			return;
		}
		reporter.Log(TF("Found %1", description));

		// Before anything is downloaded: is it for this computer, and does
		// it fit?
		if (!CheckBeforeDownload(reporter, packages, directory)) {
			reporter.Progress(0, 0, "");
			reporter.Finish(false);
			return;
		}
		std::vector<std::string> files;
		std::vector<Candidate> candidates;
		for (size_t i = 0; i < packages.size(); i++) {
			const RemotePackage& package = packages[i];
			std::string path = directory + "/" + package.fileName;
			long long got = 0;
			DownloadOutcome outcome = DownloadPackage(reporter, package, path,
				got, error);
			if (outcome == kDownloaded && package.size > 0
				&& got != package.size) {
				char have[24], want[24];
				snprintf(have, sizeof(have), "%lld", got);
				snprintf(want, sizeof(want), "%lld", package.size);
				error = TF("The file has %1 bytes, not the %2 the release "
					"gives.", have, want);
				unlink(path.c_str());
				outcome = kDownloadFailed;
			}
			if (outcome != kDownloaded) {
				reporter.Progress(0, 0, "");
				if (outcome == kDownloadFailed) {
					reporter.Log(TF("Download failed: %1", error));
					Tell(TF("Could not download %1.\n\n%2", package.fileName,
						error), B_STOP_ALERT);
				}
				for (size_t j = 0; j < files.size(); j++)
					unlink(files[j].c_str());
				reporter.Finish(false);
				return;
			}
			files.push_back(path);

			Candidate candidate;
			candidate.path = path;
			candidate.source = package.url;
			if (!package.checksumUrl.empty()) {
				// The release's own checksum: read here, compared in
				// InstallFlow.
				candidate.checksumName = package.checksumName;
				reporter.Log(TF("Checksum file: %1", package.checksumUrl));
				std::string text;
				int status = 0;
				if (Http::GetString(package.checksumUrl,
						std::vector<std::string>(), text, status, error)
					&& status == 200) {
					candidate.expectedSha256 = FindChecksum(text,
						package.fileName);
				} else
					reporter.Log(TF("Could not download %1.", package.checksumName));
			}
			candidates.push_back(candidate);
		}

		bool ok = InstallFlow(reporter, candidates, true, kInstallSystem);
		// pkgman has its own copy now.
		for (size_t i = 0; i < files.size(); i++)
			unlink(files[i].c_str());
		if (directory != DownloadDirectory())
			rmdir(directory.c_str());
		reporter.Progress(0, 0, "");
		reporter.Finish(ok);
	}).detach();
}


void
StartBuild(const BMessenger& window, const BuildRequest& request,
	bool install, InstallTarget target)
{
	std::thread([window, request, install, target]() {
		Reporter reporter(window);
		reporter.Log(TF("Making a package of %1 ...", BaseName(request.appPath)));
		reporter.Progress(0, -1, T("Making the package ..."));

		std::vector<std::string> files;
		std::string error;
		if (!BuildPackages(request, files, reporter.Logger(), error)) {
			reporter.Log(error);
			reporter.Progress(0, 0, "");
			Tell(error, B_STOP_ALERT);
			reporter.Finish(false);
			return;
		}
		std::string made;
		for (size_t i = 0; i < files.size(); i++) {
			reporter.Log(TF("Saved %1", files[i]));
			made += "  " + BaseName(files[i]) + "\n";
		}

		bool ok = true;
		if (install) {
			Candidate candidate;
			candidate.path = files[0];
			candidate.madeHere = true;
			SystemCheckRequest check;
			check.packageBytes = FileSize(files[0]);
			ok = RunPreflight(reporter, check)
				&& InstallFlow(reporter, std::vector<Candidate>(1, candidate),
					false, target);
		} else {
			reporter.Progress(0, 0, "");
			Tell(TF("Made in %1:\n\n%2", request.outputDir, made));
		}
		reporter.Progress(0, 0, "");
		reporter.Finish(ok);
	}).detach();
}
