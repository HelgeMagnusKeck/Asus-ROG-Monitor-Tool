// What is read off a display: its capabilities string, its EDID, the names
// of its inputs, and which monitor of several the tool takes.

#include "Check.h"
#include "monitor/Capabilities.h"
#include "monitor/Edid.h"
#include "monitor/Inputs.h"
#include "monitor/Monitor.h"

#include <cstring>
#include <string>
#include <vector>

using namespace rog;

namespace {

// The ROG Strix OLED XG27AQDMG Gen2's own, as it gives it.
const char* const kRogCapabilities =
    "(prot(monitor)type(lcd)model(XG27AQDMGR)cmds(01 02 03 07 0C E3 F3)vcp(02 04 08 10 12 14(03 04 05 06 07 08 09 0B) "
    "16 18 1A 52 59 5A 5B 5C 5D 5E 5F(0005) 60(0F 11 12) 61(01 02) 62 72(5000 6400 7800 8C00 A000) "
    "87(00 0A 14 1E 28 32 3C 46 50 5A 64) 8A 8D(01 02) C0 CC(01 02 03 04 05 06 07 08 09 0A 0C 0D 11 12 14 1A 1E 1F 23 24 "
    "25 26 27) D6(01 05) DC(0000 0100 0200 01 02 04 05 06 07 08 09 0A) E1(00 01) E2(0000 0100 01 02 03 04) "
    "E3(00 07 08 09 0A 0B 0C 0D 0E 0F) E4(00 01 02 03 04 05) E5(00 01 02 03 04) E6 E7(00 01) "
    "E8(01 02 03 04 05 06 07 08) E9 EA(00 01 02) EB(00 01 02 03 04 05 06 07) EC(01 FF) "
    "ED(0500 0A00 0F00 00 01 02 03 FF) EE EF F0(00 01) "
    "F2(0000 0100 0200 0300 0400 0500 0600 00 01 02 03 04 05 06) F8(00 02 04 08) F9(00 01 02 03) FA(00 01 02 03) "
    "FB(0100 0200 0300 0400 0500 0600 0700 0800 0900 0A00 0B00 01 02 03 04 05 06 07 08 09 0A 0B) FC(089F) FD(207D) FF "
    ")mswhql(1)mccs_ver(2.0)asset_eep(32)mpu_ver(01))";

// An EDID base block: ASUS's ID, a product code, a name and a serial among
// its descriptors.
std::vector<uint8_t> makeEdid(const char* name, const char* serial)
{
    std::vector<uint8_t> edid(128, 0);
    const uint8_t header[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
    std::memcpy(edid.data(), header, sizeof header);
    // "AUS": A=1, U=21, S=19, five bits each.
    edid[8] = 0x06;
    edid[9] = 0xB3;
    edid[10] = 0x1D;
    edid[11] = 0xAA;
    edid[12] = 0x15;
    edid[13] = 0xCD;
    edid[14] = 0x5B;
    edid[15] = 0x07;
    const auto descriptor = [&edid](size_t at, uint8_t tag, const char* text) {
        edid[at + 3] = tag;
        const size_t length = std::strlen(text);
        for (size_t i = 0; i < 13; ++i)
            edid[at + 5 + i] = i < length ? static_cast<uint8_t>(text[i]) : (i == length ? '\n' : ' ');
    };
    // The first descriptor a timing, as it is in a real one.
    edid[54] = 0x56;
    edid[55] = 0x5E;
    descriptor(72, 0xFC, name);
    descriptor(90, 0xFF, serial);
    return edid;
}

class StubMonitor : public Monitor
{
public:
    StubMonitor(const std::string& name, const std::string& maker)
    {
        m_info.name = name;
        m_info.manufacturer = maker;
    }
    std::optional<int> input() override { return 0x0F; }
    bool setInput(int) override { return true; }
    std::optional<ddc::VcpValue> brightness() override { return ddc::VcpValue { 100, 50 }; }
    bool setBrightness(int) override { return true; }
    bool setPowerMode(int) override { return true; }
    std::string capabilities() override { return {}; }
};

std::vector<std::unique_ptr<Monitor>> stubs(std::initializer_list<std::pair<const char*, const char*>> all)
{
    std::vector<std::unique_ptr<Monitor>> monitors;
    for (const auto& [name, maker] : all)
        monitors.push_back(std::make_unique<StubMonitor>(name, maker));
    return monitors;
}

} // namespace

int main()
{
    // ---- capabilities ----
    {
        CHECK(capabilities::model(kRogCapabilities) == "XG27AQDMGR");
        CHECK(capabilities::featureValues(kRogCapabilities, 0x60) == (std::vector<int> { 0x0F, 0x11, 0x12 }));
        CHECK(capabilities::featureValues(kRogCapabilities, 0x8D) == (std::vector<int> { 0x01, 0x02 }));
        // A feature with no values named, one the display has not, the last
        // of the list.
        CHECK(capabilities::featureValues(kRogCapabilities, 0x62).empty());
        CHECK(capabilities::featureValues(kRogCapabilities, 0x6C).empty());
        CHECK(capabilities::featureValues(kRogCapabilities, 0xFD) == (std::vector<int> { 0x207D }));
        // "E3" among cmds(...) is not the feature E3; "mccs_ver(" is no vcp(.
        CHECK_EQ(capabilities::featureValues(kRogCapabilities, 0xE3).size(), 10u);
        CHECK(capabilities::section(kRogCapabilities, "mccs_ver") == "2.0");

        // Without the parentheses round it all, lower case, cut short.
        CHECK(capabilities::featureValues("prot(monitor) vcp(10 60(0f 10 11 12 ) d6)", 0x60)
              == (std::vector<int> { 0x0F, 0x10, 0x11, 0x12 }));
        CHECK(capabilities::featureValues("(model(X)vcp(10 60(0F 11", 0x60) == (std::vector<int> { 0x0F, 0x11 }));
        CHECK(capabilities::featureValues("", 0x60).empty());
        CHECK(capabilities::featureValues("(model(X))", 0x60).empty());
        CHECK(capabilities::model("(prot(monitor)model( Dell U2720Q )").find("Dell U2720Q") == 0);
        CHECK(capabilities::model("no such thing").empty());
    }

    // ---- EDID ----
    {
        const std::vector<uint8_t> bytes = makeEdid("XG27AQDMGR", "S0MESER1AL");
        const std::optional<Edid> edid = parseEdid(bytes.data(), bytes.size());
        CHECK(edid.has_value());
        if (edid) {
            CHECK(edid->manufacturer == "AUS");
            CHECK_EQ(edid->product, 0xAA1D);
            CHECK_EQ(edid->serialNumber, 123456789u);
            CHECK(edid->name == "XG27AQDMGR");
            CHECK(edid->serial == "S0MESER1AL");
        }
        // A name that fills its descriptor has no line feed after it.
        const std::vector<uint8_t> full = makeEdid("THIRTEENCHARS", "X");
        const std::optional<Edid> fullEdid = parseEdid(full.data(), full.size());
        CHECK(fullEdid && fullEdid->name == "THIRTEENCHARS");
        // Too short, or no EDID at all.
        CHECK(!parseEdid(bytes.data(), 100));
        std::vector<uint8_t> broken = bytes;
        broken[1] = 0x00;
        CHECK(!parseEdid(broken.data(), broken.size()));
        CHECK(!parseEdid(nullptr, 0));

        CHECK(manufacturerName("AUS") == "ASUS");
        CHECK(manufacturerName("XYZ") == "XYZ");
    }

    // ---- the inputs' names ----
    {
        const std::vector<int> rog = { 0x0F, 0x11, 0x12 };
        CHECK(inputs::label(0x0F, rog) == "DisplayPort");
        CHECK(inputs::label(0x11, rog) == "HDMI 1");
        CHECK(inputs::label(0x12, rog) == "HDMI 2");
        CHECK(inputs::label(0x10, { 0x0F, 0x10 }) == "DisplayPort 2");
        CHECK(inputs::label(0x1B, rog) == "Input 1B");
        CHECK(inputs::tag(0x0F) == "DP");
        CHECK(inputs::tag(0x12) == "HDMI");
        CHECK(inputs::tag(0x1B) == "IN");

        CHECK_EQ(inputs::parse("dp"), 0x0F);
        CHECK_EQ(inputs::parse("DP2"), 0x10);
        CHECK_EQ(inputs::parse("hdmi1"), 0x11);
        CHECK_EQ(inputs::parse("HDMI-2"), 0x12);
        CHECK_EQ(inputs::parse("displayport"), 0x0F);
        CHECK_EQ(inputs::parse("DisplayPort-1"), 0x0F);
        CHECK_EQ(inputs::parse("0x11"), 0x11);
        CHECK_EQ(inputs::parse("18"), 0x12);
        CHECK_EQ(inputs::parse("hdmi3"), -1);
        CHECK_EQ(inputs::parse("thunderbolt"), -1);
        CHECK_EQ(inputs::parse(""), -1);
        CHECK_EQ(inputs::parse("0"), -1);
    }

    // ---- which monitor ----
    {
        // ASUS's before another's; the one named before either.
        auto chosen = chooseMonitor(stubs({ { "U2720Q", "DEL" }, { "XG27AQDMGR", "AUS" }, { "PG32UCDM", "AUS" } }));
        CHECK(chosen && chosen->info().name == "XG27AQDMGR");
        chosen = chooseMonitor(stubs({ { "U2720Q", "DEL" }, { "XG27AQDMGR", "AUS" }, { "PG32UCDM", "AUS" } }), "pg32");
        CHECK(chosen && chosen->info().name == "PG32UCDM");
        chosen = chooseMonitor(stubs({ { "U2720Q", "DEL" }, { "XG27AQDMGR", "AUS" } }), "u2720");
        CHECK(chosen && chosen->info().name == "U2720Q");
        // A name no monitor has: as if none were given.
        chosen = chooseMonitor(stubs({ { "U2720Q", "DEL" }, { "XG27AQDMGR", "AUS" } }), "nothing");
        CHECK(chosen && chosen->info().name == "XG27AQDMGR");
        // No ASUS: the first.
        chosen = chooseMonitor(stubs({ { "U2720Q", "DEL" }, { "27GP950", "GSM" } }));
        CHECK(chosen && chosen->info().name == "U2720Q");
        CHECK(!chooseMonitor({}));

        MonitorInfo info;
        info.name = "XG27AQDMGR";
        info.manufacturer = "AUS";
        info.product = 0xAA1D;
        CHECK(info.key() == "AUS-AA1D-XG27AQDMGR");
    }

    return checkResult("tst_monitor");
}
