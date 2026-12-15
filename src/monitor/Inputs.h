#pragma once

#include <string>
#include <vector>

// The inputs of a display as VCP feature 0x60 numbers them (VESA MCCS), and
// what to call them.
namespace rog::inputs {

// What a display of whose inputs nothing is known is taken to have:
// DisplayPort, HDMI 1 and HDMI 2 -- what the ROG monitors have.
std::vector<int> fallback();

// The kind of input `code` is, short, as a tag: "DP", "HDMI", "DVI" ...;
// "IN" for a code the standard does not name.
std::string tag(int code);

// Its name among the inputs `all` of one display: "DisplayPort" where it is
// the only one of its kind, "HDMI 1" and "HDMI 2" where there are several.
std::string label(int code, const std::vector<int>& all);

// The code a word on the command line stands for -- "dp", "hdmi2",
// "displayport-1", "0x11", "17" -- or -1.
int parse(const std::string& word);

} // namespace rog::inputs
