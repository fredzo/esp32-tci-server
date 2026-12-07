#pragma once

#include <cstddef>
#include <cstdint>

#include "rig/IRigDriver.hpp"
#include "rig/RigDriverRegistry.hpp"
#include "rig/drivers/IcomCiv.hpp"
#include "usb/IUsbSerialTransport.hpp"

namespace ets {

// IC-7300 (Mk1) over the radio's CP210x USB serial port, binary CI-V.
// Read-only apart from the operating frequency: mode and PTT are never written.
class Icom7300Driver final : public IRigDriver {
public:
    // Factory default "CI-V Address" (Hamlib ic7300.c, IC-7300 manual); must stay configurable.
    static constexpr uint8_t kDefaultCivAddress = 0x94;
    // Factory default "CI-V USB Baud Rate" setting; "Auto" also follows this rate.
    static constexpr uint32_t kBaudRate = 115200;
    // IC-7300 general coverage receive range (IC-7300 specifications).
    static constexpr uint64_t kMinFrequencyHz = 30'000;
    static constexpr uint64_t kMaxFrequencyHz = 74'800'000;
    static constexpr uint32_t kReplyTimeoutMs = 80;
    static constexpr uint8_t kLostAfterFailures = 3;

    explicit Icom7300Driver(IUsbSerialTransport& transport, uint8_t civAddress = kDefaultCivAddress);

    static RigDriverDescriptor descriptor();

    RigModel model() const override { return RigModel::IcomIc7300; }
    bool probe() override;
    RigCapabilities capabilities() const override;
    bool refreshState(RigState& state) override;
    bool setFrequency(uint64_t hz) override;
    bool setMode(RigMode mode) override;
    bool setPtt(bool enabled) override;

    uint8_t civAddress() const { return civAddress_; }

private:
    enum class SlowItem : uint8_t {
        Frequency,
        Mode,
        DataMode,
        FilterWidth,
        Tuner,
        RfPower,
        Split,
        Current,
        Identity,
        Count,
    };

    // Sends `body` and waits for the matching reply (same command, and sub-command when
    // `matchSub`), or for OK/NG. Unsolicited transceive frames are applied on the way.
    bool transact(const uint8_t* body, size_t length, bool matchSub, civ::Frame& reply);
    bool query(uint8_t command, civ::Frame& reply);
    bool query(uint8_t command, uint8_t sub, civ::Frame& reply);
    bool readMeter(uint8_t sub, uint16_t& raw);
    void handleUnsolicited(const civ::Frame& frame);
    bool poll(SlowItem item);
    bool pollTransmitState();
    void pollFastMeters();
    void applyMode(uint8_t code, uint8_t filter);
    void updateMode();
    void markFailure();

    IUsbSerialTransport& transport_;
    uint8_t civAddress_;
    civ::FrameParser parser_;
    RigState cache_;
    uint8_t modeCode_ = 0xFF;
    bool dataMode_ = false;
    uint8_t failures_ = kLostAfterFailures;
    uint8_t slowIndex_ = 0;
};

}  // namespace ets
