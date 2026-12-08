#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "core/backends/icom/CivCodec.h"

namespace AetherSDR::icom {

struct CurvePoint {
    int raw = 0;
    double value = 0.0;
};

[[nodiscard]] double interpolateCurve(std::span<const CurvePoint> curve, int raw);

[[nodiscard]] std::span<const CurvePoint> powerCurveIc705();
[[nodiscard]] std::span<const CurvePoint> powerCurveIc9700();
[[nodiscard]] std::span<const CurvePoint> powerCurveIc7300Mk2();
[[nodiscard]] std::span<const CurvePoint> powerCurveIc7851();
[[nodiscard]] double derivedPowerWatts(double relativePercent,
                                       double bandRatedWatts);
[[nodiscard]] std::span<const CurvePoint> swrCurve();
[[nodiscard]] std::span<const CurvePoint> compCurve();
[[nodiscard]] std::span<const CurvePoint> vdCurve();
[[nodiscard]] std::span<const CurvePoint> vdCurveIc7851();
[[nodiscard]] std::span<const CurvePoint> idCurve();
[[nodiscard]] std::span<const CurvePoint> idCurveIc7851();
[[nodiscard]] std::span<const CurvePoint> alcCurve();
[[nodiscard]] std::span<const CurvePoint> alcCurveIc7851();

inline constexpr double kS9DbmHf  = -73.0;
inline constexpr double kS9DbmVhf = -93.0;
[[nodiscard]] double sMeterDbm(int raw, double s9Dbm);
[[nodiscard]] constexpr bool usesVhfSReference(std::uint64_t hz) noexcept
{
    return hz >= 30'000'000ULL;
}

enum class MeterId : std::uint8_t {
    SMeter,
    Power,
    Swr,
    Alc,
    Comp,
    Vd,
    Id,
    Overflow,
    CompositeSquelch,
};

inline constexpr std::uint8_t kCompositeSquelchSub = 0x05;

enum class MeterWhen : std::uint8_t {
    Always,
    RxOnly,
    TxOnly,
};

struct MeterSpec {
    MeterId id{};
    std::uint8_t sub = 0;
    std::string_view source;
    std::string_view name;
    std::string_view unit;
    double low = 0.0;
    double high = 0.0;
    MeterWhen when = MeterWhen::Always;
    int intervalMs = 200;
    std::uint8_t cmd = cmd::kMeter;
};

[[nodiscard]] std::span<const MeterSpec> meterSpecs();
[[nodiscard]] std::span<const MeterSpec> allMeterSpecs();
[[nodiscard]] const MeterSpec* meterSpecFor(MeterId id);
[[nodiscard]] const MeterSpec* meterSpecForSub(std::uint8_t sub);
[[nodiscard]] const MeterSpec* meterSpecForCommand(std::uint8_t cmd, std::uint8_t sub);

enum class MeterCalibration : std::uint8_t {
    Uncalibrated,
    Ic705,
    Ic9700,
    Ic7300Mk2,
    Ic7851,
};

[[nodiscard]] std::span<const CurvePoint>
powerCurveForCalibration(MeterCalibration calibration);
[[nodiscard]] bool hasVoltageCalibration(MeterCalibration calibration) noexcept;
[[nodiscard]] bool hasCurrentCalibration(MeterCalibration calibration) noexcept;

[[nodiscard]] double meterValue(MeterId id, int raw, double s9Dbm,
                                MeterCalibration calibration = MeterCalibration::Ic705);

class MeterPoller {
public:
    static constexpr bool isTxTripletMeter(MeterId id) noexcept
    {
        return id == MeterId::Power || id == MeterId::Swr || id == MeterId::Alc;
    }

    void setVisible(MeterId id, bool visible);
    [[nodiscard]] bool isVisible(MeterId id) const;
    [[nodiscard]] bool isInFlight(MeterId id) const noexcept;

    void setTransmitting(bool tx) noexcept;
    [[nodiscard]] bool isTransmitting() const noexcept { return m_transmitting; }

    void setLinkRttMs(int rttMs) noexcept { m_linkRttMs = rttMs; }
    [[nodiscard]] int pollIntervalMs(MeterId id) const noexcept;

    [[nodiscard]] bool shouldPublish(MeterId id, int raw, std::int64_t nowMs,
                                     bool holdIsolatedMinimums);

    [[nodiscard]] std::vector<MeterId> due(std::int64_t nowMs);

    void markAnswered(MeterId id, std::int64_t nowMs);
    void markExpired(MeterId id, std::int64_t nowMs);
    void resetInFlight(MeterId id) noexcept;

    [[nodiscard]] std::int64_t lastReadingAtMs(MeterId id) const;

    void noteUserCommand(std::int64_t nowMs) noexcept { m_quietUntilMs = nowMs + kUserGuardMs; }
    void clearUserGuard() noexcept { m_quietUntilMs = 0; }

    void reset() noexcept;

    static constexpr int kUserGuardMs = 80;
    static constexpr int kInFlightTimeoutMs = 1500;
    static constexpr int kMinimumConfirmationMs = 200;
    static constexpr int kTxFastMinIntervalMs = 80;
    static constexpr int kTxFastMaxIntervalMs = 200;

private:
    struct State {
        bool visible = false;
        bool inFlight = false;
        std::int64_t nextDueMs = 0;
        std::int64_t sentAtMs = 0;
        std::int64_t answeredAtMs = 0;
        bool hasNonMinimumReading = false;
        std::int64_t minimumCandidateSinceMs = -1;
    };
    [[nodiscard]] State& stateFor(MeterId id);
    [[nodiscard]] const State& stateFor(MeterId id) const;
    [[nodiscard]] bool anyVisibleTripletInFlight() const noexcept;
    void syncTripletNextDue(std::int64_t nextDueMs) noexcept;
    void resetMinimumHolds() noexcept;

    static constexpr std::size_t kMeterCount = 9;
    std::array<State, kMeterCount> m_state{};
    bool m_transmitting = false;
    bool m_txTripletActive = false;
    std::int64_t m_txTripletStartedAtMs = 0;
    std::int64_t m_txTripletNextDueMs = 0;
    int m_lastPowerRaw = 0;
    int m_linkRttMs = -1;
    std::int64_t m_quietUntilMs = 0;
};

}
