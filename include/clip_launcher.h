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
    Bar1 = 4,
    Bars2 = 5,
    Bars4 = 6
};

inline double quantBeatsForMode(QuantisationMode mode, double beatsPerBar = 4.0)
{
    switch (mode)
    {
        case QuantisationMode::None:    return 0.0;
        case QuantisationMode::Eighth:  return 0.5;
        case QuantisationMode::Quarter: return 1.0;
        case QuantisationMode::Half:    return 2.0;
        case QuantisationMode::Bar1:    return beatsPerBar;
        case QuantisationMode::Bars2:   return beatsPerBar * 2.0;
        case QuantisationMode::Bars4:   return beatsPerBar * 4.0;
        default:                        return beatsPerBar;
    }
}

inline const char* quantModeLabel(QuantisationMode mode)
{
    switch (mode)
    {
        case QuantisationMode::None:    return "None";
        case QuantisationMode::Eighth:  return "1/8";
        case QuantisationMode::Quarter: return "1/4";
        case QuantisationMode::Half:    return "1/2";
        case QuantisationMode::Bar1:    return "1 Bar";
        case QuantisationMode::Bars2:   return "2 Bars";
        case QuantisationMode::Bars4:   return "4 Bars";
        default:                        return "1 Bar";
    }
}

inline double computeLaunchOffsetBeats(double currentBeat, double quantBeats, std::optional<double> customGridBeats)
{
    const double grid = customGridBeats.value_or(quantBeats);
    if (grid <= 0.0)
        return 0.0;

    const double rem = std::fmod(currentBeat, grid);
    if (rem <= 1e-6 || (grid - rem) <= 1e-6)
        return 0.0;

    return grid - rem;
}

struct ClipSlotModel
{
    int itemIndex = -1;
    std::string name;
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
    std::atomic<int> quantMode { static_cast<int>(QuantisationMode::Bar1) };
    std::atomic<double> lastBeatPos { 0.0 };
    std::atomic<double> targetBeatPos { -1.0 };

    std::atomic<uint64_t> requestSeq { 0 };
    std::atomic<int> reqTrack { -1 };
    std::atomic<int> reqSlot { -1 };
    std::atomic<int> reqFlags { 0 };

    std::atomic<uint64_t> firedSeq { 0 };
    std::atomic<int> firedTrack { -1 };
    std::atomic<int> firedSlot { -1 };
    std::atomic<int> firedFlags { 0 };
};
} // namespace rcl
