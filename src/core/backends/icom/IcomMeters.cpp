#include "core/backends/icom/IcomMeters.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace AetherSDR::icom {
namespace {

constexpr std::array<CurvePoint, 13> kPowerIc705{{
    {0, 0.0},   {21, 0.5},  {43, 1.0},  {65, 1.5},  {83, 2.0},
    {95, 2.5},  {105, 3.0}, {114, 3.5}, {124, 4.0}, {143, 5.0},
    {183, 7.5}, {213, 10.0}, {255, 12.0},
}};

constexpr std::array<CurvePoint, 4> kPowerIc7300Mk2{{
    {0, 0.0}, {143, 50.0}, {213, 100.0}, {255, 130.0},
}};

constexpr std::array<CurvePoint, 3> kPowerIc9700Relative{{
    {0, 0.0}, {143, 50.0}, {213, 100.0},
}};

constexpr std::array<CurvePoint, 3> kPowerIc7851{{
    {0, 0.0}, {143, 100.0}, {213, 200.0},
}};

constexpr std::array<CurvePoint, 5> kSwr{{
    {0, 1.0}, {48, 1.5}, {80, 2.0}, {120, 3.0}, {255, 6.4},
}};

constexpr std::array<CurvePoint, 3> kComp{{
    {0, 0.0}, {130, 15.0}, {210, 25.5},
}};

constexpr std::array<CurvePoint, 3> kCompIc7300Mk2{{
    {0, 0.0}, {130, 15.0}, {210, 30.0},
}};

constexpr std::array<CurvePoint, 3> kCompIc7851{{
    {0, 0.0}, {130, 15.0}, {241, 30.0},
}};

constexpr std::array<CurvePoint, 3> kVd{{
    {0, 0.0}, {75, 5.0}, {241, 16.0},
}};

constexpr std::array<CurvePoint, 4> kVdIc9700{{
    {0, 0.0}, {13, 10.0}, {185, 13.8}, {241, 16.0},
}};

constexpr std::array<CurvePoint, 3> kId{{
    {0, 0.0}, {121, 2.0}, {241, 4.0},
}};

constexpr std::array<CurvePoint, 3> kIdIc9700{{
    {0, 0.0}, {121, 10.0}, {241, 20.0},
}};

constexpr std::array<CurvePoint, 3> kVdIc7300Mk2{{
    {0, 0.0}, {13, 10.0}, {241, 16.0},
}};
constexpr std::array<CurvePoint, 4> kIdIc7300Mk2{{
    {0, 0.0}, {97, 10.0}, {146, 15.0}, {241, 25.0},
}};

constexpr std::array<CurvePoint, 3> kVdIc7851{{
    {151, 44.0}, {180, 48.0}, {211, 52.0},
}};
constexpr std::array<CurvePoint, 3> kIdIc7851{{
    {0, 0.0}, {165, 10.0}, {241, 15.0},
}};

constexpr std::array<CurvePoint, 2> kAlc{{
    {0, 0.0}, {120, 100.0},
}};

constexpr std::array<CurvePoint, 3> kAlcIc7851{{
    {0, 0.0}, {120, 100.0}, {255, 200.0},
}};

constexpr std::array<MeterSpec, 9> kAllSpecs{{
    {MeterId::SMeter,   meter::kSMeter,   "SLC", "LEVEL",   "dBm",  -140.0,  -10.0,
     MeterWhen::RxOnly, 100, cmd::kMeter},
    {MeterId::Power,    meter::kPower,    "TX",  "FWDPWR",  "Watts",   0.0,   12.0,
     MeterWhen::TxOnly, 80, cmd::kMeter},
    {MeterId::Swr,      meter::kSwr,      "TX",  "SWR",     "SWR",     1.0,    6.4,
     MeterWhen::TxOnly, 80, cmd::kMeter},
    {MeterId::Alc,      meter::kAlc,      "TX",  "ALC",     "Percent", 0.0,  100.0,
     MeterWhen::TxOnly, 80, cmd::kMeter},
    {MeterId::Comp,     meter::kComp,     "TX",  "COMPPEAK","dB",      0.0,   25.5,
     MeterWhen::TxOnly, 200, cmd::kMeter},
    {MeterId::Vd,       meter::kVd,       "RAD", "+13.8A",  "Volts",   0.0,   16.0,
     MeterWhen::Always, 2000, cmd::kMeter},
    {MeterId::Id,       meter::kId,       "RAD", "PACURRENT","Amps",   0.0,    4.0,
     MeterWhen::TxOnly, 250, cmd::kMeter},
    {MeterId::Overflow, meter::kOverflow, "RAD", "OVF",     "Percent", 0.0,    1.0,
     MeterWhen::RxOnly, 500, cmd::kMeter},
    {MeterId::CompositeSquelch, kCompositeSquelchSub, "SLC", "SQLCOMP", "Bool", 0.0, 1.0,
     MeterWhen::RxOnly, 200, cmd::kMeter},
}};

constexpr std::size_t kCoreMeterSpecCount = 8;

constexpr std::array<MeterId, 6> kTxPollOrder{{
    MeterId::Power,
    MeterId::Swr,
    MeterId::Alc,
    MeterId::Id,
    MeterId::Comp,
    MeterId::Vd,
}};

constexpr std::array<MeterId, 4> kRxPollOrder{{
    MeterId::SMeter,
    MeterId::CompositeSquelch,
    MeterId::Overflow,
    MeterId::Vd,
}};

std::size_t indexOf(MeterId id) noexcept { return static_cast<std::size_t>(id); }

}

double interpolateCurve(std::span<const CurvePoint> curve, int raw)
{
    if (curve.empty())
        return 0.0;
    if (raw <= curve.front().raw)
        return curve.front().value;
    if (raw >= curve.back().raw)
        return curve.back().value;

    for (std::size_t i = 1; i < curve.size(); ++i) {
        if (raw <= curve[i].raw) {
            const auto& a = curve[i - 1];
            const auto& b = curve[i];
            const int span = b.raw - a.raw;
            if (span <= 0)
                return b.value;
            const double t = static_cast<double>(raw - a.raw) / span;
            return a.value + t * (b.value - a.value);
        }
    }
    return curve.back().value;
}

std::span<const CurvePoint> powerCurveIc705() { return kPowerIc705; }
std::span<const CurvePoint> powerCurveIc9700() { return kPowerIc9700Relative; }
std::span<const CurvePoint> powerCurveIc7300Mk2() { return kPowerIc7300Mk2; }
std::span<const CurvePoint> powerCurveIc7851() { return kPowerIc7851; }
double derivedPowerWatts(double relativePercent, double bandRatedWatts)
{
    if (!std::isfinite(relativePercent) || !std::isfinite(bandRatedWatts)
        || bandRatedWatts <= 0.0) {
        return 0.0;
    }
    return std::clamp(relativePercent, 0.0, 100.0)
        * bandRatedWatts / 100.0;
}
std::span<const CurvePoint> swrCurve()        { return kSwr; }
std::span<const CurvePoint> compCurve()       { return kComp; }
std::span<const CurvePoint> vdCurve()         { return kVd; }
std::span<const CurvePoint> vdCurveIc7851()   { return kVdIc7851; }
std::span<const CurvePoint> idCurve()         { return kId; }
std::span<const CurvePoint> idCurveIc7851()   { return kIdIc7851; }
std::span<const CurvePoint> alcCurve()        { return kAlc; }
std::span<const CurvePoint> alcCurveIc7851()  { return kAlcIc7851; }

std::span<const CurvePoint>
powerCurveForCalibration(MeterCalibration calibration)
{
    switch (calibration) {
    case MeterCalibration::Ic705:
        return kPowerIc705;
    case MeterCalibration::Ic7300Mk2:
        return kPowerIc7300Mk2;
    case MeterCalibration::Ic7851:
        return kPowerIc7851;
    case MeterCalibration::Uncalibrated:
    case MeterCalibration::Ic9700:
        return {};
    }
    return {};
}

bool hasVoltageCalibration(MeterCalibration calibration) noexcept
{
    return calibration == MeterCalibration::Ic705
        || calibration == MeterCalibration::Ic9700
        || calibration == MeterCalibration::Ic7300Mk2
        || calibration == MeterCalibration::Ic7851;
}

bool hasCurrentCalibration(MeterCalibration calibration) noexcept
{
    return calibration == MeterCalibration::Ic705
        || calibration == MeterCalibration::Ic9700
        || calibration == MeterCalibration::Ic7300Mk2
        || calibration == MeterCalibration::Ic7851;
}

double sMeterDbm(int raw, double s9Dbm)
{
    const std::array<CurvePoint, 3> curve{{
        {0, s9Dbm - 54.0},
        {120, s9Dbm},
        {241, s9Dbm + 60.0},
    }};
    return interpolateCurve(curve, raw);
}

std::span<const MeterSpec> meterSpecs()
{
    return std::span<const MeterSpec>(kAllSpecs).first(kCoreMeterSpecCount);
}

std::span<const MeterSpec> allMeterSpecs() { return kAllSpecs; }

const MeterSpec* meterSpecFor(MeterId id)
{
    for (const auto& s : kAllSpecs) {
        if (s.id == id) {
            return &s;
        }
    }
    return nullptr;
}

const MeterSpec* meterSpecForSub(std::uint8_t sub)
{
    return meterSpecForCommand(cmd::kMeter, sub);
}

const MeterSpec* meterSpecForCommand(std::uint8_t cmd, std::uint8_t sub)
{
    for (const auto& s : kAllSpecs) {
        if (s.cmd == cmd && s.sub == sub) {
            return &s;
        }
    }
    return nullptr;
}

double meterValue(MeterId id, int raw, double s9Dbm, MeterCalibration calibration)
{
    switch (id) {
    case MeterId::SMeter:   return sMeterDbm(raw, s9Dbm);
    case MeterId::Power:
        if (const std::span<const CurvePoint> curve = powerCurveForCalibration(calibration);
            !curve.empty()) {
            return interpolateCurve(curve, raw);
        }
        return std::clamp(raw, 0, 255) * 100.0 / 255.0;
    case MeterId::Swr:      return interpolateCurve(kSwr, raw);
    case MeterId::Alc:
        return calibration == MeterCalibration::Ic7851
            ? interpolateCurve(kAlcIc7851, raw) : interpolateCurve(kAlc, raw);
    case MeterId::Comp:
        if (calibration == MeterCalibration::Ic7300Mk2) {
            return interpolateCurve(kCompIc7300Mk2, raw);
        }
        if (calibration == MeterCalibration::Ic7851) {
            return interpolateCurve(kCompIc7851, raw);
        }
        return interpolateCurve(kComp, raw);
    case MeterId::Vd:
        if (!hasVoltageCalibration(calibration)) {
            return 0.0;
        }
        switch (calibration) {
        case MeterCalibration::Ic705:
            return interpolateCurve(kVd, raw);
        case MeterCalibration::Ic9700:
            return interpolateCurve(kVdIc9700, raw);
        case MeterCalibration::Ic7300Mk2:
            return interpolateCurve(kVdIc7300Mk2, raw);
        case MeterCalibration::Ic7851:
            return interpolateCurve(kVdIc7851, raw);
        case MeterCalibration::Uncalibrated:
            return 0.0;
        }
        return 0.0;
    case MeterId::Id:
        if (!hasCurrentCalibration(calibration)) {
            return 0.0;
        }
        switch (calibration) {
        case MeterCalibration::Ic705:
            return interpolateCurve(kId, raw);
        case MeterCalibration::Ic9700:
            return interpolateCurve(kIdIc9700, raw);
        case MeterCalibration::Ic7300Mk2:
            return interpolateCurve(kIdIc7300Mk2, raw);
        case MeterCalibration::Ic7851:
            return interpolateCurve(kIdIc7851, raw);
        case MeterCalibration::Uncalibrated:
            return 0.0;
        }
        return 0.0;
    case MeterId::Overflow:         return raw != 0 ? 1.0 : 0.0;
    case MeterId::CompositeSquelch: return raw != 0 ? 1.0 : 0.0;
    }
    return 0.0;
}

MeterPoller::State& MeterPoller::stateFor(MeterId id) { return m_state[indexOf(id)]; }
const MeterPoller::State& MeterPoller::stateFor(MeterId id) const { return m_state[indexOf(id)]; }

void MeterPoller::setVisible(MeterId id, bool visible)
{
    State& s = stateFor(id);
    if (s.visible == visible) {
        return;
    }
    s.visible = visible;
    s.nextDueMs = 0;
    s.inFlight = false;
    if (m_transmitting && isTxTripletMeter(id)) {
        if (visible && !m_txTripletActive) {
            syncTripletNextDue(0);
        } else if (!visible && m_txTripletActive && !anyVisibleTripletInFlight()) {
            m_txTripletActive = false;
            syncTripletNextDue(0);
        }
    }
}

bool MeterPoller::isVisible(MeterId id) const { return stateFor(id).visible; }

bool MeterPoller::isInFlight(MeterId id) const noexcept { return stateFor(id).inFlight; }

bool MeterPoller::anyVisibleTripletInFlight() const noexcept
{
    for (const MeterId member : {MeterId::Power, MeterId::Swr, MeterId::Alc}) {
        const State& s = stateFor(member);
        if (s.visible && s.inFlight) {
            return true;
        }
    }
    return false;
}

void MeterPoller::syncTripletNextDue(std::int64_t nextDueMs) noexcept
{
    m_txTripletNextDueMs = nextDueMs;
    for (const MeterId member : {MeterId::Power, MeterId::Swr, MeterId::Alc}) {
        stateFor(member).nextDueMs = nextDueMs;
    }
}

void MeterPoller::setTransmitting(bool tx) noexcept
{
    if (m_transmitting == tx) {
        return;
    }
    m_transmitting = tx;
    m_txTripletActive = false;
    m_txTripletStartedAtMs = 0;
    m_txTripletNextDueMs = 0;
    if (tx) {
        clearUserGuard();
    } else {
        m_lastPowerRaw = 0;
    }
    resetMinimumHolds();
    const MeterWhen activated = tx ? MeterWhen::TxOnly : MeterWhen::RxOnly;
    for (const auto& spec : kAllSpecs) {
        if (spec.when == activated) {
            State& s = stateFor(spec.id);
            s.inFlight = false;
            s.nextDueMs = 0;
        }
    }
}

int MeterPoller::pollIntervalMs(MeterId id) const noexcept
{
    if (id == MeterId::Power || id == MeterId::Swr || id == MeterId::Alc) {
        if (m_linkRttMs < 0) {
            return kTxFastMinIntervalMs;
        }
        const std::int64_t adaptive = std::int64_t{m_linkRttMs} * 2 + 60;
        return static_cast<int>(std::clamp<std::int64_t>(
            adaptive, kTxFastMinIntervalMs, kTxFastMaxIntervalMs));
    }
    const MeterSpec* spec = meterSpecFor(id);
    return spec ? spec->intervalMs : 200;
}

bool MeterPoller::shouldPublish(MeterId id, int raw, std::int64_t nowMs,
                                bool holdIsolatedMinimums)
{
    if (id == MeterId::Power) {
        m_lastPowerRaw = m_transmitting ? std::max(0, raw) : 0;
    }
    State& state = stateFor(id);
    // Only hold isolated SWR zeros while active RF power is present; ALC and
    // zero-power SSB pauses publish immediately so gauges stay in lockstep.
    const bool minimumHoldMeter = id == MeterId::Swr;
    if (!holdIsolatedMinimums || !m_transmitting || !minimumHoldMeter) {
        state.hasNonMinimumReading = false;
        state.minimumCandidateSinceMs = -1;
        return true;
    }

    if (raw > 0) {
        state.hasNonMinimumReading = true;
        state.minimumCandidateSinceMs = -1;
        return true;
    }

    if (m_lastPowerRaw <= 0 || !state.hasNonMinimumReading) {
        state.hasNonMinimumReading = false;
        state.minimumCandidateSinceMs = -1;
        return true;
    }

    if (state.minimumCandidateSinceMs < 0) {
        state.minimumCandidateSinceMs = nowMs;
        return false;
    }

    if (nowMs - state.minimumCandidateSinceMs < kMinimumConfirmationMs) {
        return false;
    }

    state.hasNonMinimumReading = false;
    state.minimumCandidateSinceMs = -1;
    return true;
}

std::vector<MeterId> MeterPoller::due(std::int64_t nowMs)
{
    std::vector<MeterId> out;

    if (nowMs < m_quietUntilMs) {
        return out;
    }

    if (m_transmitting) {
        bool expiredTripletMember = false;
        for (const MeterId member : {MeterId::Power, MeterId::Swr, MeterId::Alc}) {
            State& s = stateFor(member);
            if (s.visible && s.inFlight && nowMs - s.sentAtMs >= kInFlightTimeoutMs) {
                s.inFlight = false;
                expiredTripletMember = true;
            }
        }
        if (m_txTripletActive && !anyVisibleTripletInFlight()) {
            m_txTripletActive = false;
            if (expiredTripletMember) {
                syncTripletNextDue(
                    std::max(nowMs, m_txTripletStartedAtMs + pollIntervalMs(MeterId::Power)));
            }
        }
    }

    bool dispatchedTriplet = false;
    const std::span<const MeterId> order = m_transmitting
        ? std::span<const MeterId>(kTxPollOrder)
        : std::span<const MeterId>(kRxPollOrder);
    for (const MeterId id : order) {
        const MeterSpec* spec = meterSpecFor(id);
        if (!spec) {
            continue;
        }
        State& s = stateFor(spec->id);

        if (!s.visible) {
            continue;
        }
        if (spec->when == MeterWhen::TxOnly && !m_transmitting) {
            continue;
        }
        if (spec->when == MeterWhen::RxOnly && m_transmitting) {
            continue;
        }

        if (m_transmitting && isTxTripletMeter(spec->id)) {
            if (m_txTripletActive || nowMs < m_txTripletNextDueMs) {
                continue;
            }
            s.inFlight = true;
            s.sentAtMs = nowMs;
            out.push_back(spec->id);
            dispatchedTriplet = true;
            continue;
        }

        if (s.inFlight) {
            if (nowMs - s.sentAtMs < kInFlightTimeoutMs) {
                continue;
            }
        }
        if (nowMs < s.nextDueMs) {
            continue;
        }

        s.inFlight = true;
        s.sentAtMs = nowMs;
        out.push_back(spec->id);
    }
    if (dispatchedTriplet) {
        m_txTripletActive = true;
        m_txTripletStartedAtMs = nowMs;
    }
    return out;
}

void MeterPoller::markAnswered(MeterId id, std::int64_t nowMs)
{
    State& s = stateFor(id);
    s.inFlight = false;
    s.answeredAtMs = nowMs;
    if (m_transmitting && isTxTripletMeter(id)) {
        if (m_txTripletActive && !anyVisibleTripletInFlight()) {
            m_txTripletActive = false;
            syncTripletNextDue(nowMs + pollIntervalMs(MeterId::Power));
        }
        return;
    }
    s.nextDueMs = nowMs + pollIntervalMs(id);
}

void MeterPoller::markExpired(MeterId id, std::int64_t nowMs)
{
    State& s = stateFor(id);
    if (!s.inFlight) {
        return;
    }
    s.inFlight = false;
    if (m_transmitting && isTxTripletMeter(id)) {
        if (m_txTripletActive && !anyVisibleTripletInFlight()) {
            m_txTripletActive = false;
            syncTripletNextDue(
                std::max(nowMs, m_txTripletStartedAtMs + pollIntervalMs(MeterId::Power)));
        }
        return;
    }
    s.nextDueMs = nowMs;
}

void MeterPoller::resetInFlight(MeterId id) noexcept
{
    State& s = stateFor(id);
    s.inFlight = false;
    if (m_transmitting && isTxTripletMeter(id) && m_txTripletActive
        && !anyVisibleTripletInFlight()) {
        m_txTripletActive = false;
        syncTripletNextDue(0);
    }
}

std::int64_t MeterPoller::lastReadingAtMs(MeterId id) const
{
    return stateFor(id).answeredAtMs;
}

void MeterPoller::reset() noexcept
{
    for (auto& s : m_state) {
        s = State{};
    }
    m_transmitting = false;
    m_txTripletActive = false;
    m_txTripletStartedAtMs = 0;
    m_txTripletNextDueMs = 0;
    m_lastPowerRaw = 0;
    m_linkRttMs = -1;
    m_quietUntilMs = 0;
}

void MeterPoller::resetMinimumHolds() noexcept
{
    m_lastPowerRaw = 0;
    for (State& state : m_state) {
        state.hasNonMinimumReading = false;
        state.minimumCandidateSinceMs = -1;
    }
}

}
