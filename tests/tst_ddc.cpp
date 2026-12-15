// DDC/CI's messages and their replies, and whole exchanges against a display
// played by the test: one that answers, one that is busy at first, one that
// gives its capabilities in fragments.

#include "Check.h"
#include "monitor/Ddc.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace rog;

namespace {

// A reply as a display sends it: its address, the length, the payload, the
// checksum (seeded with 0x50).
std::vector<uint8_t> reply(const std::vector<uint8_t>& payload)
{
    std::vector<uint8_t> out { 0x6E, static_cast<uint8_t>(0x80 | payload.size()) };
    out.insert(out.end(), payload.begin(), payload.end());
    uint8_t sum = 0x50;
    for (const uint8_t b : out)
        sum ^= b;
    out.push_back(sum);
    return out;
}

// A display on the other end of the bus: shows `input`, takes a set, hands
// out `capabilities` 32 characters at a time, and answers the first
// `busy` requests with the null message.
class FakeDisplay : public ddc::Bus
{
public:
    int input = 0x0F;
    std::string capabilities;
    int busy = 0;
    int writes = 0;

    bool write(const uint8_t* data, size_t size) override
    {
        ++writes;
        m_pending.clear();
        // Whole, and with its checksum right, or it is ignored.
        if (size < 4 || data[0] != 0x51 || size != static_cast<size_t>((data[1] & 0x7F) + 3))
            return true;
        uint8_t sum = 0x6E;
        for (size_t i = 0; i + 1 < size; ++i)
            sum ^= data[i];
        if (sum != data[size - 1])
            return true;
        if (busy > 0) {
            --busy;
            m_pending = reply({});
            return true;
        }
        const uint8_t* p = data + 2;
        if (p[0] == 0x01 && p[1] == 0x60) {
            m_pending = reply({ 0x02, 0x00, 0x60, 0x00, 0x00, 0x12, 0x00, static_cast<uint8_t>(input) });
        } else if (p[0] == 0x01) {
            m_pending = reply({ 0x02, 0x01, p[1], 0x00, 0x00, 0x00, 0x00, 0x00 });   // unsupported
        } else if (p[0] == 0x03 && p[1] == 0x60) {
            input = p[3];
        } else if (p[0] == 0xF3) {
            const size_t offset = static_cast<size_t>((p[1] << 8) | p[2]);
            const std::string part = offset < capabilities.size() ? capabilities.substr(offset, 32) : std::string();
            std::vector<uint8_t> payload { 0xE3, p[1], p[2] };
            payload.insert(payload.end(), part.begin(), part.end());
            m_pending = reply(payload);
        }
        return true;
    }

    bool read(uint8_t* data, size_t size) override
    {
        std::fill(data, data + size, uint8_t { 0 });
        std::copy(m_pending.begin(), m_pending.begin() + static_cast<long>(std::min(size, m_pending.size())), data);
        return true;
    }

private:
    std::vector<uint8_t> m_pending;
};

// One whose cable is out: nothing acknowledges.
class DeadBus : public ddc::Bus
{
public:
    bool write(const uint8_t*, size_t) override { return false; }
    bool read(uint8_t*, size_t) override { return false; }
};

} // namespace

int main()
{
    // The messages, byte for byte, as ddcutil puts them on the wire.
    CHECK(ddc::vcpGetRequest(0x10) == (std::vector<uint8_t> { 0x51, 0x82, 0x01, 0x10, 0xAC }));
    CHECK(ddc::vcpGetRequest(0x60) == (std::vector<uint8_t> { 0x51, 0x82, 0x01, 0x60, 0xDC }));
    CHECK(ddc::vcpSetRequest(0x60, 0x11) == (std::vector<uint8_t> { 0x51, 0x84, 0x03, 0x60, 0x00, 0x11, 0xC9 }));
    CHECK(ddc::capabilitiesRequest(0x0020) == (std::vector<uint8_t> { 0x51, 0x83, 0xF3, 0x00, 0x20, 0x6F }));

    // A VCP reply: read whole, or not at all.
    {
        std::vector<uint8_t> good = reply({ 0x02, 0x00, 0x60, 0x00, 0x00, 0x12, 0x00, 0x0F });
        const auto value = ddc::parseVcpReply(good.data(), good.size(), 0x60);
        CHECK(value.has_value());
        CHECK_EQ(value ? value->current : 0, 0x0F);
        CHECK_EQ(value ? value->maximum : 0, 0x12);
        // For another feature, cut short, its checksum off, a null message,
        // one the display says it has not: nothing.
        CHECK(!ddc::parseVcpReply(good.data(), good.size(), 0x10));
        CHECK(!ddc::parseVcpReply(good.data(), good.size() - 1, 0x60));
        std::vector<uint8_t> bad = good;
        bad[9] ^= 0x01;
        CHECK(!ddc::parseVcpReply(bad.data(), bad.size(), 0x60));
        const std::vector<uint8_t> null = reply({});
        CHECK(!ddc::parseVcpReply(null.data(), null.size(), 0x60));
        const std::vector<uint8_t> unsupported = reply({ 0x02, 0x01, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00 });
        CHECK(!ddc::parseVcpReply(unsupported.data(), unsupported.size(), 0x60));
        CHECK(!ddc::parseVcpReply(nullptr, 0, 0x60));
    }

    // A capabilities fragment.
    {
        const std::vector<uint8_t> part = reply({ 0xE3, 0x00, 0x20, 'v', 'c', 'p', '(' });
        const auto fragment = ddc::parseCapabilitiesReply(part.data(), part.size());
        CHECK(fragment.has_value());
        CHECK_EQ(fragment ? fragment->offset : 0, 0x20);
        CHECK(fragment && fragment->text == "vcp(");
    }

    // Whole exchanges.
    {
        FakeDisplay display;
        display.input = 0x11;
        const auto value = ddc::getVcp(display, ddc::kInputSource);
        CHECK(value && value->current == 0x11);
        CHECK(ddc::setVcp(display, ddc::kInputSource, 0x12));
        CHECK_EQ(display.input, 0x12);
        // A feature the display has not.
        CHECK(!ddc::getVcp(display, 0xAB));
    }
    {
        // Busy twice, then there.
        FakeDisplay display;
        display.busy = 2;
        const auto value = ddc::getVcp(display, ddc::kInputSource);
        CHECK(value && value->current == 0x0F);
        CHECK_EQ(display.writes, 3);
    }
    {
        // The string in fragments: 32 characters a time, an empty one last.
        FakeDisplay display;
        display.capabilities = "(prot(monitor)type(lcd)model(XG27AQDMGR)cmds(01 02 03 07 0C E3 F3)"
                               "vcp(02 04 08 10 12 60(0F 11 12) 62 8D(01 02))mccs_ver(2.0))";
        CHECK(ddc::readCapabilities(display) == display.capabilities);
        // One that ends on a fragment's edge.
        display.capabilities = std::string(64, 'x');
        CHECK(ddc::readCapabilities(display) == display.capabilities);
        // None at all.
        display.capabilities.clear();
        CHECK(ddc::readCapabilities(display).empty());
    }
    {
        DeadBus dead;
        CHECK(!ddc::getVcp(dead, ddc::kInputSource));
        CHECK(!ddc::setVcp(dead, ddc::kInputSource, 0x11));
        CHECK(ddc::readCapabilities(dead).empty());
    }

    return checkResult("tst_ddc");
}
