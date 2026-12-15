// Line wrapping for the log and the dialogs, done here instead of by
// BTextView: BTextView breaks a long word wherever it runs out of room (a URL
// after "pkgman.rainygirl."), and a wrapped line starts at the left edge
// even when the line itself is indented.
//
// WrapLine breaks at spaces; a word wider than a whole line is broken after
// a '/' when it has one that fits (so a URL breaks between its parts), and
// only otherwise between two characters (a SHA-256). Continuation lines get
// the line's own leading spaces. Width is measured by the caller's
// function (BFont::StringWidth in the app), so this is plain C++ the host
// tests can run.
#ifndef RIW_TEXT_WRAP_H
#define RIW_TEXT_WRAP_H

#include <string>
#include <vector>

namespace textwrap {

// The length of the UTF-8 character that starts at text[i].
inline size_t
CharLength(const std::string& text, size_t i)
{
	unsigned char c = (unsigned char)text[i];
	size_t length = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
	if (i + length > text.size())
		length = text.size() - i;
	return length;
}


// How many bytes of `word` fit in `width` (at least one character, so the
// caller always makes progress): up to and including the last '/' that fits
// when there is one past the start, otherwise as many characters as fit.
template<typename Measure>
size_t
FittingPrefix(const std::string& word, float width, Measure measure)
{
	size_t fit = 0;
	size_t lastSlash = 0;
	for (size_t i = 0; i < word.size();) {
		size_t next = i + CharLength(word, i);
		if (measure(word.substr(0, next)) > width)
			break;
		if (word[i] == '/' && next < word.size())
			lastSlash = next;
		fit = next;
		i = next;
	}
	if (fit == 0)
		return CharLength(word, 0);
	if (fit < word.size() && lastSlash > 0)
		return lastSlash;
	return fit;
}


// Wraps one line (no '\n' in it) to `width`; appends the pieces to `out`.
template<typename Measure>
void
WrapLine(const std::string& line, float width, Measure measure,
	std::vector<std::string>& out)
{
	size_t start = line.find_first_not_of(' ');
	if (start == std::string::npos) {
		out.push_back(line);
		return;
	}
	std::string indent = line.substr(0, start);
	// An indent that leaves no room for text is dropped.
	if (measure(indent + "MMMM") > width)
		indent.clear();

	std::vector<std::string> words;
	size_t pos = start;
	while (pos < line.size()) {
		size_t end = line.find(' ', pos);
		if (end == std::string::npos)
			end = line.size();
		if (end > pos)
			words.push_back(line.substr(pos, end - pos));
		pos = end + 1;
	}

	std::string current = indent;
	bool empty = true;
	for (size_t i = 0; i < words.size(); i++) {
		std::string word = words[i];
		std::string candidate = empty ? current + word : current + " " + word;
		if (measure(candidate) <= width) {
			current = candidate;
			empty = false;
			continue;
		}
		if (!empty) {
			out.push_back(current);
			current = indent;
			empty = true;
		}
		// A word wider than a whole line: in pieces.
		while (measure(current + word) > width) {
			size_t take = FittingPrefix(word, width - measure(current), measure);
			out.push_back(current + word.substr(0, take));
			word.erase(0, take);
			current = indent;
		}
		current += word;
		empty = word.empty();
	}
	if (!empty || out.empty() || current != indent)
		out.push_back(current);
}


// Wraps every line of `text`, keeping its line breaks.
template<typename Measure>
std::string
WrapText(const std::string& text, float width, Measure measure)
{
	std::vector<std::string> lines;
	size_t pos = 0;
	while (true) {
		size_t end = text.find('\n', pos);
		std::string line = text.substr(pos,
			end == std::string::npos ? std::string::npos : end - pos);
		if (line.empty())
			lines.push_back(line);
		else
			WrapLine(line, width, measure, lines);
		if (end == std::string::npos)
			break;
		pos = end + 1;
	}
	std::string result;
	for (size_t i = 0; i < lines.size(); i++) {
		if (i > 0)
			result += '\n';
		result += lines[i];
	}
	return result;
}


// The width of the widest word of `text` (spaces and line breaks separate
// words): how wide a dialog has to be for nothing to break inside a word.
template<typename Measure>
float
WidestWord(const std::string& text, Measure measure)
{
	float widest = 0;
	size_t pos = 0;
	while (pos < text.size()) {
		size_t end = text.find_first_of(" \n", pos);
		if (end == std::string::npos)
			end = text.size();
		if (end > pos) {
			float width = measure(text.substr(pos, end - pos));
			if (width > widest)
				widest = width;
		}
		pos = end + 1;
	}
	return widest;
}

}	// namespace textwrap

#endif	// RIW_TEXT_WRAP_H
