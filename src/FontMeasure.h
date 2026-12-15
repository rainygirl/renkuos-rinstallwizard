// A width function for textwrap:: (TextWrap.h) that asks the app_server for
// each distinct character's width once, instead of for every candidate line:
// wrapping a long log on a resize would otherwise be thousands of round
// trips. Kerning is not counted; wrap a few pixels short of the edge.
#ifndef RIW_FONT_MEASURE_H
#define RIW_FONT_MEASURE_H

#include "TextWrap.h"

#include <Font.h>

#include <map>
#include <memory>
#include <string>

class FontMeasure {
public:
	explicit FontMeasure(const BFont& font)
		:
		fFont(font),
		fWidths(new std::map<std::string, float>)
	{
	}

	float operator()(const std::string& text) const
	{
		float width = 0;
		for (size_t i = 0; i < text.size();) {
			size_t length = textwrap::CharLength(text, i);
			std::string character = text.substr(i, length);
			std::map<std::string, float>::iterator found
				= fWidths->find(character);
			if (found == fWidths->end()) {
				float w = fFont.StringWidth(character.c_str());
				found = fWidths->insert(std::make_pair(character, w)).first;
			}
			width += found->second;
			i += length;
		}
		return width;
	}

private:
	BFont fFont;
	// Shared by the copies the wrap functions take.
	std::shared_ptr<std::map<std::string, float> > fWidths;
};

#endif	// RIW_FONT_MEASURE_H
