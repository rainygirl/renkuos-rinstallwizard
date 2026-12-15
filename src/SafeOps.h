// A copy of SafeOps.h from R AppMarket (github.com/rainygirl/renkuos-rappmarket,
// at its commit 33d7dc9 "Accept a backup signing key"), kept self-contained
// so R InstallWizard builds on its own. Change it there first and copy it
// over; R InstallWizard's own use of it is in Safety.h and Jobs.cpp.
//
// R InstallWizard uses the keys, the SHA256SUMS parser and the pkgman plan
// guard from here. Its own https client and libcrypto (Crypto.h) download
// and check the files, so the curl/openssl helpers below go unused.
//
// The checks R AppMarket runs before it lets pkgman change anything:
//
//  - the repository signature: pkgman.rainygirl.com publishes, next to each
//    repository's `repo`, `repo.info` and packages/*.hpkg, a SHA256SUMS list
//    of them and SHA256SUMS.sig, an Ed25519 signature of that list (base64).
//    The list is checked with the public keys below (openssl, as
//    verify-repo.sh does on the command line); the repository index pkgman
//    has cached must then be one the list names. pkgman checks every package
//    it downloads against the checksum in that index, so this covers the
//    packages too. A package file the app downloads itself is checked
//    against the list directly.
//
//  - the plan: pkgman run once without -y, answering "n", prints what it
//    would change (see ParsePkgmanPlan); a plan that would remove packages
//    nobody asked to remove, or touch the system package, is refused.
//
//  - why a download failed (curl's exit status, see ClassifyCurlExit), and
//    which requested packages are already installed in a version the
//    repository does not exceed (FindAlreadyCurrent).
//
// Also the app's own small text formats: the history of what it changed
// (AppendHistory, ParseHistory) and a repository's changelogs
// (ParseChangelog, ChangelogSince).
//
// Plain C++98 and std::string only, no Haiku API: the same code builds with
// gcc2 and on a development host, where tests/safeops_test.cpp runs it.
#ifndef RAPPMARKET_SAFEOPS_H
#define RAPPMARKET_SAFEOPS_H

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include <sys/wait.h>

namespace safeops {

// The key that signs SHA256SUMS on pkgman.rainygirl.com. SHA-256 of its DER
// form (openssl pkey -pubin -outform DER | openssl dgst -sha256):
// 1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323
static const char* kSigningKeyPEM =
	"-----BEGIN PUBLIC KEY-----\n"
	"MCowBQYDK2VwAyEADZT5/zWLDTgN26iS2NQxrKFwPfXLCtfKf3vCwnbKFis=\n"
	"-----END PUBLIC KEY-----\n";

// The backup key, used only if the one above is ever retired; a list signed
// with it is accepted the same. Fingerprint:
// 6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a
static const char* kBackupSigningKeyPEM =
	"-----BEGIN PUBLIC KEY-----\n"
	"MCowBQYDK2VwAyEAcI/psrO8bDFOZ+Q3eXLRfKY9HA6wqcC3i4uoCo1mPFc=\n"
	"-----END PUBLIC KEY-----\n";

// The keys a signed list is accepted from, in the order they are tried:
// index 0 the signing key, 1 the backup.
static const char* const kTrustedKeys[] = { kSigningKeyPEM, kBackupSigningKeyPEM };
static const int kTrustedKeyCount = 2;

static const char* kSignedHost = "pkgman.rainygirl.com";


// --- shell helpers ----------------------------------------------------------

inline std::string
Quote(const std::string& text)
{
	std::string quoted("'");
	for (size_t i = 0; i < text.size(); i++) {
		if (text[i] == '\'')
			quoted += "'\\''";
		else
			quoted += text[i];
	}
	quoted += "'";
	return quoted;
}


// Runs `command` (through /bin/sh) and returns its stdout. *exitStatus is the
// exit code, or -1 when it did not exit normally.
inline std::string
Run(const std::string& command, int* exitStatus = NULL)
{
	std::string result;
	if (exitStatus != NULL)
		*exitStatus = -1;
	FILE* pipe = popen(command.c_str(), "r");
	if (pipe == NULL)
		return result;
	char buffer[4096];
	size_t n;
	while ((n = fread(buffer, 1, sizeof(buffer), pipe)) > 0)
		result.append(buffer, n);
	int status = pclose(pipe);
	if (exitStatus != NULL && status != -1 && WIFEXITED(status))
		*exitStatus = WEXITSTATUS(status);
	return result;
}


inline bool
ReadFile(const std::string& path, std::string* contents)
{
	FILE* file = fopen(path.c_str(), "rb");
	if (file == NULL)
		return false;
	contents->erase();
	char buffer[4096];
	size_t n;
	while ((n = fread(buffer, 1, sizeof(buffer), file)) > 0)
		contents->append(buffer, n);
	fclose(file);
	return true;
}


inline bool
WriteFile(const std::string& path, const std::string& contents)
{
	FILE* file = fopen(path.c_str(), "wb");
	if (file == NULL)
		return false;
	bool ok = fwrite(contents.data(), 1, contents.size(), file) == contents.size();
	return fclose(file) == 0 && ok;
}


inline std::string
Trim(const std::string& text)
{
	size_t start = 0, end = text.size();
	while (start < end && isspace((unsigned char)text[start]))
		start++;
	while (end > start && isspace((unsigned char)text[end - 1]))
		end--;
	return text.substr(start, end - start);
}


inline void
SplitLines(const std::string& text, std::vector<std::string>* lines)
{
	size_t start = 0;
	while (start < text.size()) {
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(start, end - start);
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);
		lines->push_back(line);
		start = end + 1;
	}
}


inline void
SplitWords(const std::string& text, std::vector<std::string>* words)
{
	size_t i = 0;
	while (i < text.size()) {
		while (i < text.size() && isspace((unsigned char)text[i]))
			i++;
		size_t start = i;
		while (i < text.size() && !isspace((unsigned char)text[i]))
			i++;
		if (i > start)
			words->push_back(text.substr(start, i - start));
	}
}


inline bool
IsSha256Hex(const std::string& text)
{
	if (text.size() != 64)
		return false;
	for (size_t i = 0; i < text.size(); i++) {
		if (!isxdigit((unsigned char)text[i]))
			return false;
	}
	return true;
}


inline std::string
Lower(const std::string& text)
{
	std::string lower(text);
	for (size_t i = 0; i < lower.size(); i++)
		lower[i] = (char)tolower((unsigned char)lower[i]);
	return lower;
}


// Whether `name` is a command the shell finds in PATH.
inline bool
HaveCommand(const std::string& name)
{
	int status;
	Run("command -v " + Quote(name) + " >/dev/null 2>&1", &status);
	return status == 0;
}


// --- why a download failed --------------------------------------------------

enum FetchProblem {
	kFetchOK = 0,
	kFetchNoCurl,      // the shell found no curl (127) or could not run it (126)
	kFetchDNS,         // the host name did not resolve
	kFetchTLS,         // TLS handshake or certificate (a wrong clock, often)
	kFetchNetwork,     // no connection, timed out, or the connection broke
	kFetchHTTP,        // the server answered with an error (curl -f)
	kFetchOther
};


// What curl's exit status (as safeops::Run reports it: -1 when it did not
// exit normally) says went wrong.
inline FetchProblem
ClassifyCurlExit(int status)
{
	switch (status) {
		case 0:
			return kFetchOK;
		case 126:
		case 127:
			return kFetchNoCurl;
		case 5:		// proxy name
		case 6:		// host name
			return kFetchDNS;
		case 35:	// TLS handshake
		case 51:	// peer certificate / host name mismatch
		case 53:	// TLS engine
		case 54:
		case 58:	// local certificate
		case 59:	// cipher
		case 60:	// peer certificate cannot be verified
		case 66:	// TLS engine init
		case 77:	// CA certificate file
		case 80:	// TLS shutdown
		case 82:	// CRL
		case 83:	// certificate issuer check
		case 90:	// pinned public key
		case 91:	// certificate status
			return kFetchTLS;
		case 7:		// could not connect
		case 28:	// timed out
		case 52:	// empty reply
		case 55:	// send error
		case 56:	// receive error
			return kFetchNetwork;
		case 22:	// HTTP status >= 400 with -f
			return kFetchHTTP;
		default:
			return kFetchOther;
	}
}


// Whether a failed `curl -f` may have been an HTTP error, worth asking the
// server for its status code: 22, and 56, which some curl 8 builds return
// for -f's "The requested URL returned error" over HTTP/2.
inline bool
MayBeHttpError(int status)
{
	return status == 22 || status == 56;
}


// ClassifyCurlExit, with the status code the server answered a second
// request with ("404"; "000" or empty when there was no answer).
inline FetchProblem
ClassifyCurlFailure(int status, const std::string& httpCode)
{
	if (MayBeHttpError(status)) {
		int code = atoi(httpCode.c_str());
		if (code >= 400)
			return kFetchHTTP;
		if (status == 22)
			return kFetchHTTP;
	}
	return ClassifyCurlExit(status);
}


// --- SHA256SUMS -------------------------------------------------------------

// path -> hash. A path can be listed more than once (an earlier published
// copy of a file of the same name); any listed hash is accepted for it.
typedef std::multimap<std::string, std::string> SignedSums;


// "<sha256>  <path>" (or "<sha256> *<path>") per line; anything else is
// ignored. False when no line was usable.
inline bool
ParseSha256Sums(const std::string& text, SignedSums* sums)
{
	sums->clear();
	std::vector<std::string> lines;
	SplitLines(text, &lines);
	for (size_t i = 0; i < lines.size(); i++) {
		const std::string& line = lines[i];
		size_t space = line.find(' ');
		if (space == std::string::npos)
			continue;
		std::string hash = line.substr(0, space);
		size_t pathStart = space;
		while (pathStart < line.size() && line[pathStart] == ' ')
			pathStart++;
		if (pathStart < line.size() && line[pathStart] == '*')
			pathStart++;
		std::string path = line.substr(pathStart);
		if (!IsSha256Hex(hash) || path.empty())
			continue;
		sums->insert(std::make_pair(path, Lower(hash)));
	}
	return !sums->empty();
}


inline bool
SumsAllow(const SignedSums& sums, const std::string& path, const std::string& hash)
{
	if (!IsSha256Hex(hash))
		return false;
	std::string wanted = Lower(hash);
	std::pair<SignedSums::const_iterator, SignedSums::const_iterator> range
		= sums.equal_range(path);
	for (SignedSums::const_iterator it = range.first; it != range.second; ++it) {
		if (it->second == wanted)
			return true;
	}
	return false;
}


// SHA-256 of a file, lower-case hex; empty when it cannot be read.
inline std::string
FileSha256(const std::string& path)
{
	FILE* probe = fopen(path.c_str(), "rb");
	if (probe == NULL)
		return std::string();
	fclose(probe);
	std::string output = Run("openssl dgst -sha256 -r " + Quote(path) + " 2>/dev/null");
	std::vector<std::string> words;
	SplitWords(output, &words);
	if (words.empty() || !IsSha256Hex(words[0]))
		return std::string();
	return Lower(words[0]);
}


enum SignatureResult {
	kSignatureOK = 0,
	kSignatureDownloadFailed,
	kSignatureBad
};


inline std::string
MakeTempDir()
{
	return Trim(Run("mktemp -d 2>/dev/null"));
}


inline void
RemoveTree(const std::string& path)
{
	if (!path.empty())
		Run("rm -rf " + Quote(path));
}


// Checks the base64 signature in sigPath over the file at sumsPath with
// `publicKeyPEM` and, when it holds, parses that same file into *sums.
// workDir is a private directory to put the key and the decoded signature in.
inline SignatureResult
VerifySumsFiles(const std::string& sumsPath, const std::string& sigPath,
	const std::string& publicKeyPEM, const std::string& workDir, SignedSums* sums)
{
	sums->clear();
	std::string keyPath = workDir + "/key.pem";
	std::string rawSigPath = workDir + "/sig.bin";
	if (!WriteFile(keyPath, publicKeyPEM))
		return kSignatureBad;
	Run("rm -f " + Quote(rawSigPath));
	int status;
	Run("openssl base64 -d -A -in " + Quote(sigPath) + " -out " + Quote(rawSigPath)
		+ " >/dev/null 2>&1", &status);
	if (status != 0)
		return kSignatureBad;
	Run("openssl pkeyutl -verify -rawin -pubin -inkey " + Quote(keyPath)
		+ " -in " + Quote(sumsPath) + " -sigfile " + Quote(rawSigPath)
		+ " >/dev/null 2>&1", &status);
	if (status != 0)
		return kSignatureBad;
	std::string text;
	if (!ReadFile(sumsPath, &text) || !ParseSha256Sums(text, sums))
		return kSignatureBad;
	return kSignatureOK;
}


// VerifySumsFiles with each of `keys` in turn (count of them): good when any
// of them verifies. *usedKey, when given, is the index of the key that did
// (-1 when none did).
inline SignatureResult
VerifySumsWithKeys(const std::string& sumsPath, const std::string& sigPath,
	const char* const* keys, int count, const std::string& workDir, SignedSums* sums,
	int* usedKey = NULL)
{
	if (usedKey != NULL)
		*usedKey = -1;
	sums->clear();
	for (int i = 0; i < count; i++) {
		if (VerifySumsFiles(sumsPath, sigPath, keys[i], workDir, sums) == kSignatureOK) {
			if (usedKey != NULL)
				*usedKey = i;
			return kSignatureOK;
		}
	}
	return kSignatureBad;
}


// Downloads <baseURL>/SHA256SUMS and SHA256SUMS.sig and checks them with the
// trusted keys (see VerifySumsWithKeys). *curlStatus, when given, is curl's
// exit status for the first download that failed (0 when both came);
// *usedKey, the kTrustedKeys index that verified (-1 for none).
inline SignatureResult
FetchSignedSums(const std::string& baseURL, SignedSums* sums, int* curlStatus = NULL,
	int* usedKey = NULL)
{
	sums->clear();
	if (curlStatus != NULL)
		*curlStatus = 0;
	if (usedKey != NULL)
		*usedKey = -1;
	std::string dir = MakeTempDir();
	if (dir.empty())
		return kSignatureDownloadFailed;
	std::string sumsPath = dir + "/SHA256SUMS";
	std::string sigPath = dir + "/SHA256SUMS.sig";
	int sumsStatus, sigStatus;
	Run("curl -fsS -m 60 -o " + Quote(sumsPath) + " " + Quote(baseURL + "/SHA256SUMS")
		+ " < /dev/null >/dev/null 2>&1", &sumsStatus);
	Run("curl -fsS -m 60 -o " + Quote(sigPath) + " " + Quote(baseURL + "/SHA256SUMS.sig")
		+ " < /dev/null >/dev/null 2>&1", &sigStatus);
	if (curlStatus != NULL)
		*curlStatus = sumsStatus != 0 ? sumsStatus : sigStatus;
	SignatureResult result = kSignatureDownloadFailed;
	if (sumsStatus == 0 && sigStatus == 0)
		result = VerifySumsWithKeys(sumsPath, sigPath, kTrustedKeys, kTrustedKeyCount,
			dir, sums, usedKey);
	RemoveTree(dir);
	return result;
}


// The signed base URL for a repository URL of pkgman.rainygirl.com
// ("https://pkgman.rainygirl.com/arm64", whatever scheme or trailing slash
// it was configured with); empty for any other host.
inline std::string
SignedRepoURL(const std::string& url)
{
	size_t hostStart = url.find("://");
	hostStart = hostStart == std::string::npos ? 0 : hostStart + 3;
	size_t pathStart = url.find('/', hostStart);
	std::string host = Lower(url.substr(hostStart,
		pathStart == std::string::npos ? std::string::npos : pathStart - hostStart));
	if (host != kSignedHost || pathStart == std::string::npos)
		return std::string();
	std::string path = url.substr(pathStart);
	while (path.size() > 1 && path[path.size() - 1] == '/')
		path.erase(path.size() - 1);
	if (path.size() <= 1)
		return std::string();
	return std::string("https://") + kSignedHost + path;
}


// --- pkgman's plan -----------------------------------------------------------
//
// Without -y, pkgman install/update/uninstall prints (src/bin/pkgman/
// PackageManager.cpp, ConfirmChanges and _PrintResult):
//
//   The following changes will be made:
//     in <installation location>:
//       install package <name>-<version> from repository <repo>
//       install package <name>-<version> from local file
//       upgrade package <name>-<old version> to <new version> from ...
//       reinstall package <name>-<version> from ...    (newer pkgman only)
//       uninstall package <name>-<version>
//   Continue? [yes/no] (yes) :
//
// then reads the answer from stdin; "n" makes it exit(1) without changing
// anything. When there is nothing to change it prints "Nothing to do." (on
// stderr) instead. Package names never contain '-'.

struct PlannedChange {
	std::string action;    // install, upgrade, reinstall, uninstall
	std::string name;
	std::string version;   // the version installed now (upgrade, uninstall)
	                       // or to be installed (install, reinstall)
	std::string newVersion; // upgrade only
	std::string line;      // as pkgman printed it, trimmed
};


struct Plan {
	bool found;            // the "following changes" list was there
	bool asked;            // and the "Continue?" question after it
	bool nothingToDo;
	std::vector<PlannedChange> changes;

	Plan() : found(false), asked(false), nothingToDo(false) {}
};


inline void
SplitVersionedName(const std::string& text, std::string* name, std::string* version)
{
	size_t dash = text.find('-');
	if (dash == std::string::npos) {
		*name = text;
		version->erase();
	} else {
		*name = text.substr(0, dash);
		*version = text.substr(dash + 1);
	}
}


inline void
ParsePkgmanPlan(const std::string& output, Plan* plan)
{
	*plan = Plan();
	std::vector<std::string> lines;
	SplitLines(output, &lines);
	bool inList = false;
	for (size_t i = 0; i < lines.size(); i++) {
		std::string line = Trim(lines[i]);
		if (line == "Nothing to do.")
			plan->nothingToDo = true;
		if (line == "The following changes will be made:") {
			plan->found = true;
			inList = true;
			continue;
		}
		if (!inList)
			continue;
		if (line.substr(0, 9) == "Continue?") {
			inList = false;
			plan->asked = true;
			continue;
		}
		std::vector<std::string> words;
		SplitWords(line, &words);
		if (words.size() < 3 || words[1] != "package")
			continue;
		PlannedChange change;
		change.action = words[0];
		change.line = line;
		SplitVersionedName(words[2], &change.name, &change.version);
		if (change.action == "upgrade") {
			if (words.size() < 5 || words[3] != "to")
				continue;
			change.newVersion = words[4];
		} else if (change.action != "install" && change.action != "reinstall"
				&& change.action != "uninstall") {
			continue;
		}
		plan->changes.push_back(change);
	}
}


enum PlanOutcome {
	kPlanListed,           // the changes are in plan.changes
	kPlanNothingToDo,
	kPlanCrashed,          // pkgman died (a signal, "Abort") before it asked
	kPlanNone              // it stopped by itself without a plan (no match,
	                       // problems): its output says why
};


// How the plan run ended, from what it printed (ParsePkgmanPlan) and the
// shell's exit status (safeops::Run: -1 when the shell itself did not exit
// normally; 128 + the signal when pkgman was killed by one). Answering "n"
// makes pkgman exit with 1, so only a signal counts as a crash -- and a
// list it never asked about may be cut short, so it is not trusted then.
inline PlanOutcome
ClassifyPlanRun(const Plan& plan, int exitStatus)
{
	bool killed = exitStatus < 0 || exitStatus >= 128;
	if (plan.nothingToDo && !plan.found)
		return kPlanNothingToDo;
	if (killed && !plan.asked)
		return kPlanCrashed;
	return plan.found ? kPlanListed : kPlanNone;
}


// The packages the system itself is made of: never changed from here.
inline bool
IsSystemPackage(const std::string& name)
{
	return name == "haiku" || name == "haiku_loader" || name == "haiku_x86";
}


inline bool
Contains(const std::vector<std::string>& list, const std::string& value)
{
	for (size_t i = 0; i < list.size(); i++) {
		if (list[i] == value)
			return true;
	}
	return false;
}


// Compares two package versions: <0, 0, >0 (BPackageVersion::Compare in the
// app).
typedef int (*VersionCompareFunction)(const std::string& a, const std::string& b);


// The planned changes R AppMarket refuses, as pkgman printed them:
//  - any change to the system packages (IsSystemPackage);
//  - removing a package that is not one of `requested` (an uninstall job's
//    own packages are fine; an upgrade replaces a package and is not a
//    removal);
//  - moving a package that is not one of `requested` to a lower version.
inline void
FindUnsafeChanges(const Plan& plan, const std::vector<std::string>& requested,
	bool uninstalling, VersionCompareFunction compare,
	std::vector<std::string>* offending)
{
	for (size_t i = 0; i < plan.changes.size(); i++) {
		const PlannedChange& change = plan.changes[i];
		bool asked = Contains(requested, change.name);
		bool unsafe = false;
		if (IsSystemPackage(change.name))
			unsafe = true;
		else if (change.action == "uninstall")
			unsafe = !(uninstalling && asked);
		else if (change.action == "upgrade" && !asked && compare != NULL)
			unsafe = compare(change.newVersion, change.version) < 0;
		if (unsafe)
			offending->push_back(change.line);
	}
}

// --- packages that are already current ---------------------------------------
//
// pkgman install/update of a package whose installed version is newer than
// the repository's has crashed pkgman ("Abort"; seen with a package
// installed from a local file). Such packages are not handed to it.

struct CurrentPackage {
	std::string name;
	std::string installed;
	std::string available;  // the repository's newest
};


typedef std::map<std::string, std::string> NameVersionMap;


// Splits `requested` into the packages to hand to pkgman (*remaining) and
// those installed in a version at least the repository's newest
// (*current). A package the repository has no version for, or that is not
// installed, is left to pkgman.
inline void
FindAlreadyCurrent(const std::vector<std::string>& requested,
	const NameVersionMap& installed, const NameVersionMap& available,
	VersionCompareFunction compare, std::vector<CurrentPackage>* current,
	std::vector<std::string>* remaining)
{
	for (size_t i = 0; i < requested.size(); i++) {
		const std::string& name = requested[i];
		NameVersionMap::const_iterator have = installed.find(name);
		NameVersionMap::const_iterator best = available.find(name);
		if (have != installed.end() && best != available.end()
				&& !have->second.empty() && !best->second.empty()
				&& compare(have->second, best->second) >= 0) {
			CurrentPackage package;
			package.name = name;
			package.installed = have->second;
			package.available = best->second;
			current->push_back(package);
		} else
			remaining->push_back(name);
	}
}


// --- history -------------------------------------------------------------------
//
// Every install, update, uninstall and revert R AppMarket runs is appended to
// ~/config/settings/RAppMarket_history, one line per package, oldest first:
//
//   <unix time>\t<action>\t<package>\t<from version>\t<to version>\t<result>
//
// action: install, update, uninstall, revert; a version is empty when the
// package was not installed (before an install, after an uninstall); result:
// ok, failed, refused (stopped before pkgman changed anything). The file is
// cut back to its newest kHistoryMaxLines lines when it grows past them.

static const size_t kHistoryMaxLines = 1000;

struct HistoryEntry {
	long long time;
	std::string action;
	std::string name;
	std::string from;
	std::string to;
	std::string result;

	HistoryEntry() : time(0) {}
};


// A field as written: no tabs or line breaks inside it.
inline std::string
HistoryField(const std::string& text)
{
	std::string field(text);
	for (size_t i = 0; i < field.size(); i++) {
		if (field[i] == '\t' || field[i] == '\n' || field[i] == '\r')
			field[i] = ' ';
	}
	return field;
}


inline std::string
FormatHistoryLine(const HistoryEntry& entry)
{
	char time[32];
	snprintf(time, sizeof(time), "%lld", entry.time);
	return std::string(time) + "\t" + HistoryField(entry.action) + "\t"
		+ HistoryField(entry.name) + "\t" + HistoryField(entry.from) + "\t"
		+ HistoryField(entry.to) + "\t" + HistoryField(entry.result) + "\n";
}


// False for a line that is not one (too few fields, no time, no package).
inline bool
ParseHistoryLine(const std::string& line, HistoryEntry* entry)
{
	std::vector<std::string> fields;
	size_t start = 0;
	while (true) {
		size_t tab = line.find('\t', start);
		fields.push_back(line.substr(start,
			tab == std::string::npos ? std::string::npos : tab - start));
		if (tab == std::string::npos)
			break;
		start = tab + 1;
	}
	if (fields.size() < 6 || fields[0].empty() || fields[2].empty())
		return false;
	for (size_t i = 0; i < fields[0].size(); i++) {
		if (!isdigit((unsigned char)fields[0][i]))
			return false;
	}
	entry->time = atoll(fields[0].c_str());
	entry->action = fields[1];
	entry->name = fields[2];
	entry->from = fields[3];
	entry->to = fields[4];
	entry->result = fields[5];
	return true;
}


// The file's entries, newest first; lines that are not entries are skipped.
inline void
ParseHistory(const std::string& text, std::vector<HistoryEntry>* entries)
{
	std::vector<std::string> lines;
	SplitLines(text, &lines);
	for (size_t i = lines.size(); i > 0; i--) {
		HistoryEntry entry;
		if (ParseHistoryLine(lines[i - 1], &entry))
			entries->push_back(entry);
	}
}


// The last `maxLines` lines of `text` (all of it when it has no more).
inline std::string
CapHistory(const std::string& text, size_t maxLines)
{
	std::vector<std::string> lines;
	SplitLines(text, &lines);
	if (lines.size() <= maxLines)
		return text;
	std::string kept;
	for (size_t i = lines.size() - maxLines; i < lines.size(); i++)
		kept += lines[i] + "\n";
	return kept;
}


// Appends `entries` to the history file at `path` and, when it then holds
// more than `maxLines` lines, rewrites it with the newest `maxLines`.
inline bool
AppendHistory(const std::string& path, const std::vector<HistoryEntry>& entries,
	size_t maxLines = kHistoryMaxLines)
{
	if (entries.empty())
		return true;
	FILE* file = fopen(path.c_str(), "ab");
	if (file == NULL)
		return false;
	bool ok = true;
	for (size_t i = 0; i < entries.size(); i++) {
		std::string line = FormatHistoryLine(entries[i]);
		if (fwrite(line.data(), 1, line.size(), file) != line.size())
			ok = false;
	}
	if (fclose(file) != 0)
		ok = false;

	std::string text;
	if (!ReadFile(path, &text))
		return false;
	std::string capped = CapHistory(text, maxLines);
	if (capped.size() == text.size())
		return ok;
	std::string temporary = path + ".new";
	if (!WriteFile(temporary, capped) || rename(temporary.c_str(), path.c_str()) != 0) {
		remove(temporary.c_str());
		return false;
	}
	return ok;
}


// --- changelogs ----------------------------------------------------------------
//
// <repository>/changelogs/<package>.txt (or <package>.<lang>.txt), plain
// UTF-8: blocks that start with a line "== <version>-<revision>", the text
// about that version below it. Anything before the first such line is
// ignored.

struct ChangelogEntry {
	std::string version;
	std::string text;
};


inline void
ParseChangelog(const std::string& input, std::vector<ChangelogEntry>* entries)
{
	std::string text(input);
	if (text.size() >= 3 && (unsigned char)text[0] == 0xef
			&& (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
		text.erase(0, 3);
	std::vector<std::string> lines;
	SplitLines(text, &lines);
	ChangelogEntry* current = NULL;
	for (size_t i = 0; i < lines.size(); i++) {
		const std::string& line = lines[i];
		if (line.size() > 3 && line.substr(0, 3) == "== ") {
			std::string version = Trim(line.substr(3));
			if (!version.empty()) {
				ChangelogEntry entry;
				entry.version = version;
				entries->push_back(entry);
				current = &entries->back();
				continue;
			}
		}
		if (current == NULL)
			continue;
		if (current->text.empty() && Trim(line).empty())
			continue;
		current->text += line + "\n";
	}
	for (size_t i = 0; i < entries->size(); i++) {
		std::string& body = (*entries)[i].text;
		while (!body.empty() && isspace((unsigned char)body[body.size() - 1]))
			body.erase(body.size() - 1);
	}
}


struct NewerFirst {
	NewerFirst(VersionCompareFunction compare) : fCompare(compare) {}
	bool operator()(const ChangelogEntry& a, const ChangelogEntry& b) const
	{
		return fCompare(a.version, b.version) > 0;
	}
	VersionCompareFunction fCompare;
};


// The entries for versions newer than `installed` and, when `latest` is
// given, not newer than it: what an update to `latest` brings. Newest first.
inline void
ChangelogSince(const std::vector<ChangelogEntry>& entries, const std::string& installed,
	const std::string& latest, VersionCompareFunction compare,
	std::vector<ChangelogEntry>* newer)
{
	for (size_t i = 0; i < entries.size(); i++) {
		const ChangelogEntry& entry = entries[i];
		if (compare(entry.version, installed) <= 0)
			continue;
		if (!latest.empty() && compare(entry.version, latest) > 0)
			continue;
		newer->push_back(entry);
	}
	std::stable_sort(newer->begin(), newer->end(), NewerFirst(compare));
}

} // namespace safeops

#endif // RAPPMARKET_SAFEOPS_H
