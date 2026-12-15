#pragma once

#include <string>
#include <vector>

// The capabilities string a display answers DDC/CI's capabilities request
// with, as far as the tool reads it:
//   (prot(monitor)type(lcd)model(XG27AQDMGR)cmds(01 02 ...)vcp(02 04 ... 60(0F 11 12) ...)mccs_ver(2.0))
namespace rog::capabilities {

// What stands in the parentheses after `name` -- "model", "vcp" -- or empty.
std::string section(const std::string& text, const std::string& name);

// The display's own name for itself: model(...).
std::string model(const std::string& text);

// The values the display lists for VCP feature `feature` -- for 0x60 its
// inputs -- in its order; empty where it lists none.
std::vector<int> featureValues(const std::string& text, int feature);

} // namespace rog::capabilities
