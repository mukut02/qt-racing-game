#ifndef ENGINEEVENTS_H
#define ENGINEEVENTS_H

#include <QtGlobal>

// Things that happened during a simulation step, for audio, UI and game feel to react to (plan E7, G7).
// Delivered through a plain std::function (GameEngine::setEventListener), so listeners need no Qt GUI.
struct EngineEvent {
    enum Type { Collision,
                NearMiss,
                Overtake,
                SectorComplete,
                Finish,
                GearChange,
                DriftBanked /* a = points, b = chain */,
                Penalty /* a = total penalty seconds, b = reason: 0 track limits, 1 blame, 2 false start, 3 pit lane speeding */,
                Warning /* b = reason as for Penalty */,
                StartLight /* a = lights lit so far */,
                GreenFlag,
                Achievement /* a = index into achievementDefs() */,
                Takeoff /* the car left the road over a crest */,
                Landing /* a = landing severity 0..100, b = 1 when it was a hard landing (health lost) */,
                PitEntry /* the player turned into the pit lane (Endurance) */,
                PitStopStart /* a = compound fitted (0 soft, 1 medium, 2 hard), b = litres being added */,
                PitStopDone /* a = compound fitted */,
                FuelEmpty /* the tank ran dry (once per race) */,
                TyresWorn /* wear passed the grip cliff (once per race) */,
                NitroStart /* the player's nitro began to burn */,
                NitroEnd /* it stopped: released, or the bar ran dry (a = 1 when dry) */,
                KerbHit /* the wheels met the rumble strip at speed (a = -1 left, 1 right) */,
                BoostStart /* a strong slipstream draft or nitro began to push the car */,
                LapComplete /* a = laps completed, b = 1 when the final lap starts now, value = the lap time */ };
    Type type = Collision;
    int a = 0;       // NearMiss: points. Overtake: positions gained. Finish: final position. GearChange: new gear. SectorComplete: sector.
    int b = 0;       // NearMiss: combo. Overtake: new position. Finish: coins earned.
    qreal value = 0; // reserved for severity (Collision) once the world-space collision work lands (D3)
};

#endif // ENGINEEVENTS_H
