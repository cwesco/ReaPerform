#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace rcl
{
enum class QuantisationMode : int
{
    None = 0,
    Eighth = 1,
    Quarter = 2,
    Half = 3,
    OneBar = 4,
    TwoBars = 5,
    FourBars = 6
};

inline double quantBeatsForMode(QuantisationMode mode, double beatsPerBar)
{
    switch (mode)
    {
        case QuantisationMode::None:     return 0.0;
        case QuantisationMode::Eighth:   return 0.5;
        case QuantisationMode::Quarter:  return 1.0;
        case QuantisationMode::Half:     return 2.0;
        case QuantisationMode::OneBar:   return beatsPerBar;
        case QuantisationMode::TwoBars:  return beatsPerBar * 2.0;
        case QuantisationMode::FourBars: return beatsPerBar * 4.0;
    }
    return beatsPerBar;
}

inline const char* quantModeLabel(QuantisationMode mode)
{
    switch (mode)
    {
        case QuantisationMode::None:     return "None";
        case QuantisationMode::Eighth:   return "1/8";
        case QuantisationMode::Quarter:  return "1/4";
        case QuantisationMode::Half:     return "1/2";
        case QuantisationMode::OneBar:   return "1 Bar";
        case QuantisationMode::TwoBars:  return "2 Bars";
        case QuantisationMode::FourBars: return "4 Bars";
    }
    return "1 Bar";
}

// Pure beat/loop launch offset calculation
inline double computeLaunchOffsetBeats(double currentBeat,
                                       double quantStepBeats,
                                       std::optional<std::pair<double, double>> loopRangeBeats)
{
    if (quantStepBeats <= 0.0)
        return 0.0;

    double quantisedPos = (std::floor(currentBeat / quantStepBeats) + 1.0) * quantStepBeats;
    if (quantisedPos < 0.0)
        quantisedPos = 0.0;

    if (!loopRangeBeats.has_value())
        return quantisedPos - currentBeat;

    const double loopStart = loopRangeBeats->first;
    const double loopEnd = loopRangeBeats->second;
    if (loopEnd <= loopStart || quantisedPos < loopEnd)
        return quantisedPos - currentBeat;

    double wrappedPos = (std::floor(loopStart / quantStepBeats) + 1.0) * quantStepBeats;
    if (wrappedPos < loopStart || wrappedPos >= loopEnd)
        wrappedPos = loopStart;

    if (currentBeat >= loopStart && currentBeat < loopEnd)
        return (loopEnd - currentBeat) + (wrappedPos - loopStart);

    return wrappedPos - currentBeat;
}

struct ClipSlotModel
{
    std::string name;
    int itemIndex = -1;
    int fixedLane = -1;
    bool isPlaying = false;
    bool playQueued = false;
    bool stopQueued = false;
};

struct TrackColumnModel
{
    int trackIndex = 0;
    std::string name;
    std::vector<ClipSlotModel> slots;
};

struct RealtimeSyncState
{
    std::atomic<uint64_t> requestSeq { 0 };
    std::atomic<uint64_t> firedSeq { 0 };
    std::atomic<int> reqTrack { -1 };
    std::atomic<int> reqSlot { -1 };
    std::atomic<int> reqFlags { 0 }; // bit 0: scene, bit 1: stopAll
    std::atomic<int> firedTrack { -1 };
    std::atomic<int> firedSlot { -1 };
    std::atomic<int> firedFlags { 0 };
    std::atomic<int> quantMode { static_cast<int>(QuantisationMode::OneBar) };
    std::atomic<double> lastBeatPos { 0.0 };
    std::atomic<double> targetBeatPos { -1.0 };
};
} // namespace rcl
