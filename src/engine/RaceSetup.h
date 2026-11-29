#ifndef RACESETUP_H
#define RACESETUP_H

// One race's setup as the menu, the multiplayer room and the replay describe it (plan D12 start style, plan D9
// time of day and weather). Pure data: the engine applies it with GameEngine::applyRaceSetup().

#include "GameTypes.h"
#include "RaceRules.h"

// Standing: five lights, then go. Rolling: a pace-car lap with the throttle locked, then green, no lights.
// Qualifying: the grid comes from a qualifying lap (lights start as Standing).
enum class StartStyle { Standing = 0, Rolling = 1, Qualifying = 2 };
constexpr int kStartStyleCount = 3;

struct RaceSetup {
    RaceMode mode = RaceMode::Classic;
    StartStyle start = StartStyle::Standing;
    TimeOfDay timeOfDay = TIME_SUNSET;
    Weather weather = WEATHER_CLEAR;

    bool isValid() const {
        return int(mode) >= 0 && int(mode) < kRaceModeCount && int(start) >= 0 && int(start) < kStartStyleCount &&
               int(timeOfDay) >= 0 && int(timeOfDay) <= int(TIME_NIGHT) && int(weather) >= 0 && int(weather) < kWeatherCount;
    }
    bool operator==(const RaceSetup& o) const {
        return mode == o.mode && start == o.start && timeOfDay == o.timeOfDay && weather == o.weather;
    }
};

#endif // RACESETUP_H
