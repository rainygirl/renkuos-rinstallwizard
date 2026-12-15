// Host test of src/TextWrap.h: one unit of width per character.
#include "TextWrap.h"

#include <cstdio>
#include <string>

namespace {

int gFailures = 0;

float
Chars(const std::string& text)
{
	float count = 0;
	for (size_t i = 0; i < text.size(); i += textwrap::CharLength(text, i))
		count++;
	return count;
}


void
Expect(const char* what, const std::string& got, const std::string& expected)
{
	if (got == expected) {
		printf("ok    %s\n", what);
		return;
	}
	printf("FAIL  %s\n  got:      [%s]\n  expected: [%s]\n", what, got.c_str(),
		expected.c_str());
	gFailures++;
}

}	// namespace


int
main()
{
	Expect("short line unchanged",
		textwrap::WrapText("  Vendor: RENKU", 40, Chars), "  Vendor: RENKU");
	Expect("wraps at spaces, keeps the indent",
		textwrap::WrapText("  one two three four", 12, Chars),
		"  one two\n  three four");
	Expect("URL breaks after a slash, not after a dot",
		textwrap::WrapText("  Matches (https://pkgman.rainygirl.com/arm64).", 32, Chars),
		"  Matches\n  (https://pkgman.rainygirl.com/\n  arm64).");
	Expect("a word without a slash breaks between characters",
		textwrap::WrapText("  SHA-256: 0123456789abcdef0123", 14, Chars),
		"  SHA-256:\n  0123456789ab\n  cdef0123");
	Expect("line breaks and empty lines are kept",
		textwrap::WrapText("Install this?\n\nname 1.0\n", 40, Chars),
		"Install this?\n\nname 1.0\n");
	Expect("UTF-8 is not cut inside a character",
		textwrap::WrapText("\xed\x95\x9c\xea\xb8\x80\xed\x95\x9c\xea\xb8\x80", 3, Chars),
		"\xed\x95\x9c\xea\xb8\x80\xed\x95\x9c\n\xea\xb8\x80");
	Expect("an indent wider than the line is dropped",
		textwrap::WrapText("      abcdefgh", 6, Chars), "abcdef\ngh");
	char widest[32];
	snprintf(widest, sizeof(widest), "%g", textwrap::WidestWord(
		"From: /boot/home/t/x.hpkg\nSHA-256: abc", Chars));
	Expect("widest word", widest, "19");

	printf(gFailures == 0 ? "== PASS\n" : "== FAIL (%d)\n", gFailures);
	return gFailures == 0 ? 0 : 1;
}
