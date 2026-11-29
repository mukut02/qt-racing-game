#ifndef GAMETYPES_H
#define GAMETYPES_H

// Plain enums shared by the simulation and the renderers. No Qt GUI types here, so the simulation can be
// built and run without a display (plan E7).

enum TrackTheme {
    THEME_SUNSET_COAST = 0,
    THEME_ALPINE_CLIMB = 1,
    THEME_NEON_METROPOLIS = 2,
    THEME_RED_ROCK = 3
};

// Weather (plan D9). Rain lowers grip and brings the wipers; fog shortens the view.
enum Weather {
    WEATHER_CLEAR = 0,
    WEATHER_RAIN = 1,
    WEATHER_FOG = 2
};
constexpr int kWeatherCount = 3;

enum TimeOfDay {
    TIME_DAY = 0,
    TIME_SUNSET = 1,
    TIME_NIGHT = 2
};

enum VehicleType {
    VEHICLE_SPORTS_RED = 0,
    VEHICLE_SEDAN_SILVER = 1,
    VEHICLE_SUV_BLACK = 2,
    VEHICLE_COMPACT_BLUE = 3,
    VEHICLE_TRUCK_SEMI = 4
};

enum SceneryType {
    SCENERY_PALM_TREE = 0,
    SCENERY_PINE_TREE = 1,
    SCENERY_STREETLIGHT = 2,
    SCENERY_CACTUS = 3,
    SCENERY_BOULDER = 4,
    SCENERY_BILLBOARD_1 = 5,
    SCENERY_BILLBOARD_2 = 6,
    SCENERY_GUARDRAIL = 7,
    SCENERY_HIGHWAY_GANTRY = 8,
    SCENERY_WIND_TURBINE = 9,
    SCENERY_ROCK_ARCH = 10,
    SCENERY_UTILITY_POLE = 11,
    SCENERY_HOARDING_NEON = 12
};

#endif // GAMETYPES_H
