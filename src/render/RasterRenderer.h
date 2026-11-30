#ifndef RASTERRENDERER_H
#define RASTERRENDERER_H

#include <QHash>
#include "GameEngine.h"
#include "RasterAssets.h"
#include <QPainter>
#include <QImage>
#include <QVector>
#include <QStringList>

class RasterRenderer {
public:
    RasterRenderer();

    // HUD layout switches (plan G8). The window decides them from the camera and the player's U toggle.
    struct HudOptions {
        // Announcements (plan G7): one centre banner and a ticker from the window's queue. With bannerQueue off the
        // old alert box in the side panel shows lastAnnouncement instead.
        bool bannerQueue = true;
        QString bannerText;         // "" = no centre banner
        int bannerPrio = 0;         // 3 race event, 4 penalty or warning, 5 finish or wreck: colours the banner
        qreal bannerAge = 0.0;      // real seconds since it appeared (fades in)
        QStringList ticker;         // small rows, newest first
        QVector<qreal> tickerAges;  // seconds since each row appeared (same order), for the slide and fade
        qreal tickerSeconds = 2.0, tickerInSeconds = 0.18, tickerOutSeconds = 0.4, tickerSlidePx = 36.0; // from data/feel.json
        qreal overtakePulse = 0.0;  // 1 at an overtake, falling to 0: the position badge flashes green (plan G7)
        int overtakeGained = 0;     // positions gained by the pass that set it
        // The drift score meter (plan G7): fades in while sliding, shows the points just banked, then fades out.
        qreal driftMeterAlpha = 0.0;
        int driftBankedPoints = 0;  // the last banked drift, shown while the meter fades (0 = none)
        qreal driftSmokeMaxAlpha = 0.5; // from data/feel.json
        bool broadcastPanels = true; // standings tower and track map
        bool resultsOpen = false;    // the results screen replaces the old finish board
        bool mph = false;            // speed units (plan G10)
        bool postFx = true;          // vignette and grading overlay (plan G10)
        bool glassEffects = true;    // windshield reflection and dirt / bug layer (cockpit only; render-side, no sim effect)
        // Accessibility (plan G15)
        qreal hudScale = 1.0;       // 0.75 .. 1.5
        bool highContrast = false;  // solid panel backgrounds
        bool colorBlind = false;    // blue / yellow / orange instead of green / amber / red, plus shapes
        bool reducedMotion = false; // no camera shake, speed streaks or flashes
        bool windshieldHud = false;  // the speed and gear hologram on the glass (plan G8: off by default, it sits in the road view)
        bool hideHud = false;       // title and menus: the game world behind them has no HUD text
        qreal cockpitPitch = 0.06;  // first-person view tilt in screen heights: + looks down (horizon moves up). -0.12 .. 0.27, steps of 0.03
        // Game feel (plan G7): kerb shake and edge streaks, and the speed-streak gain while boosting. Zero or one = off.
        qreal extraShakePx = 0.0;   // extra world shake in pixels, decaying (kerb hits)
        qreal kerbFlash = 0.0;      // 0..1 red and white streaks on one side
        int kerbSide = 1;           // -1 left, +1 right
        qreal streakGain = 1.0;     // speed streak alpha multiplier (1.5 while boosting)
    };
    void setHudOptions(const HudOptions& o) { m_hud = o; }

    // Field-of-view scale for the road projection (plan G7): 1 is the normal lens, above 1 widens the view. Set by the
    // window from speed, boost and near misses. Mirrors and the race-flow camera always use 1.
    void setFovScale(qreal s) { m_fovScale = s; }
    qreal fovScale() const { return m_fovScale; }

    // Road draw distance in segments for clear weather and for the view (plan R9). Fog keeps its own short distance
    // and the rear-view mirror its own. Presentation only: it never changes the simulation.
    void setDrawSegments(int n) { m_drawSegments = qMax(16, n); }
    int drawSegments() const { return m_drawSegments; }

    // Scenery density (plan R9): 0 draws every roadside object, 1 every second one, 2 every fourth, chosen by a hash of the
    // track segment index so the thinning does not flicker. Gantries always draw. Presentation only.
    void setSceneryDensity(int level) { m_sceneryDensity = qBound(0, level, 2); }
    int sceneryDensity() const { return m_sceneryDensity; }

    // Race-flow camera (plan G6): offsets from the chase camera, set by the window during the fly-by and the orbit.
    // Presentation only: the simulation never reads it. While active the view is drawn as the chase view.
    struct CameraRig {
        bool active = false;
        qreal xOffsetNorm = 0.0;  // road widths to the side (+ right)
        qreal zOffset = 0.0;      // world units along the track; negative = behind the car
        qreal heightOffset = 0.0; // world units up
    };
    void setCameraRig(const CameraRig& r) { m_rig = r; }
    const CameraRig& cameraRig() const { return m_rig; }

    // Text of the camera button in the top bar for this player's view ("" when none is shown). Exposed for tests.
    static QString cameraHintText(const PlayerCar& player);

    // Horizon row in screen pixels for the current options and render player (exposed for tests).
    qreal cameraHorizon(const GameEngine& engine, int h) const;

    // Main render call
    void render(QPainter& painter, const GameEngine& engine, int screenWidth, int screenHeight, qreal dt = 0.016);
    // render() = renderWorld() + renderOverlay(). The window draws the world into a smaller image for the render-scale
    // presets (plan R4b) and the overlay at full size on top. Call renderWorld first each frame: it advances render state.
    void renderWorld(QPainter& painter, const GameEngine& engine, int screenWidth, int screenHeight, qreal dt = 0.016);
    void renderOverlay(QPainter& painter, const GameEngine& engine, int screenWidth, int screenHeight);
    void renderThirdPersonPlayerCar(QPainter& p, const GameEngine& engine, int w, int h);
    // The projected road surface at a distance ahead of the race-flow camera (plan G6). False when that depth is not drawn.
    bool roadAtDepth(const PlayerCar& player, qreal segLen, qreal depth, qreal& screenX, qreal& screenY, qreal& screenW) const;
    // Glass tint and the cars seen through the side windows, alone (exposed for tests: the mirrors and blind-spot warning
    // are drawn over the same glass and would hide the car's own pixels).
    void renderSideWindowsAndAdjacentCars(QPainter& p, const GameEngine& engine, int w, int h);

private:
    HudOptions m_hud;
    CameraRig m_rig;
    // The camera's position along the track: the player's, moved by the rig for the road, scenery and traffic (not mirrors).
    qreal cameraZ(const PlayerCar& player, bool isMirror) const { return (m_rig.active && !isMirror) ? player.worldZ + m_rig.zOffset : player.worldZ; }
    mutable QHash<quint64, QImage> m_glowCache;
    // Where the horizon sits on screen. In the cockpit view it follows the player's view tilt and looks down a little on
    // descents, so the road dropping away below the dash stays visible. Stateless: it depends only on the options and the
    // render player, so physics and determinism are untouched.
    // One offset for the whole cockpit (dash, wheel, wipers, head-up readout) so they move together as a rigid body:
    // body roll and pitch, bumps and engine vibration, kept small. Deterministic, no random numbers.
    QPoint cockpitOffset(const PlayerCar& player) const;
    // The dash image tinted for the time of day (cached): dark and blue at night, warm at sunset. Only the dash pixels are
    // tinted, never the see-through glass.
    const QImage& dashboardFor(TimeOfDay tod) const;
    mutable QImage m_dashNight, m_dashSunset;
    // Lit scenery at night (plan D9). Lamps, signs and gantries make their own light; everything else is dimmed once and
    // cached. The glow goes behind a sign and in front of a streetlight, both in the sprite's own coordinates.
    const QImage& sceneryFor(SceneryType type, TimeOfDay tod) const;
    mutable QHash<int, QImage> m_sceneryNight;
    void drawSignHalo(QPainter& p, SceneryType type, int w, int h) const;
    void drawLampLight(QPainter& p, int w, int h) const;
    // Cached soft glow sprites, drawn additively: a light that blooms without building a gradient every frame.
    const QImage& glowSprite(const QColor& c, int radius) const;
    void drawGlow(QPainter& p, const QPointF& centre, const QColor& c, int radius, qreal strength, bool additive = true) const;
    void renderRainSpray(QPainter& p, const GameEngine& engine, int w, int h) const; // plan D9
    int shownSpeed(qreal kmh) const { return qRound(m_hud.mph ? kmh * 0.621371 : kmh); }
    // Good / warning / bad colours that stay apart under red-green colour blindness (Okabe-Ito blue, yellow, vermillion).
    QColor goodColor() const { return m_hud.colorBlind ? QColor(0, 114, 178) : QColor(40, 225, 90); }
    QColor warnColor() const { return m_hud.colorBlind ? QColor(240, 228, 66) : QColor(255, 180, 30); }
    QColor badColor() const { return m_hud.colorBlind ? QColor(213, 94, 0) : QColor(255, 45, 45); }
    const char* speedUnit() const { return m_hud.mph ? "MPH" : "KM/H"; }
    void renderBackdrop(QPainter& p, const GameEngine& engine, int w, int h);
    void renderApproachingMountains(QPainter& p, const GameEngine& engine, int w, int h, qreal horizonY);
    void renderRoad(QPainter& p, const GameEngine& engine, int w, int h, bool isMirror, qreal mirrorOffsetAngle = 0);
    void renderSceneryAndCars(QPainter& p, const GameEngine& engine, int w, int h, bool isMirror, qreal mirrorOffsetAngle = 0);
    void renderNightHeadlights(QPainter& p, const GameEngine& engine, int w, int h);
    void renderRearviewMirror(QPainter& p, const GameEngine& engine, int w, int h, bool updateContent = true);
    void renderSideMirrors(QPainter& p, const GameEngine& engine, int w, int h, bool updateLeft = true, bool updateRight = true);
    void renderBlindSpotWarnings(QPainter& p, const GameEngine& engine, int w, int h); // amber lights in the mirrors
    void renderSidewaysPOV(QPainter& p, const GameEngine& engine, int w, int h, bool lookLeft);
    void renderCockpit(QPainter& p, const GameEngine& engine, int w, int h);
    void renderRearCockpitView(QPainter& p, const GameEngine& engine, int w, int h);
    void renderDashboardInstruments(QPainter& p, const GameEngine& engine, int dashX, int dashY, int w, int h);
    void renderInfotainmentScreen(QPainter& p, const GameEngine& engine, const QRect& screenRect);
    void renderSteeringWheel(QPainter& p, const GameEngine& engine, int w, int h);
    void renderDynamicGlassReflections(QPainter& p, const GameEngine& engine, int w, int h);
    void renderAnimatedWipers(QPainter& p, const GameEngine& engine, int w, int h, int dashX, int dashY);
    void renderWindshieldHolographicHUD(QPainter& p, const GameEngine& engine, int w, int h, int dashX, int dashY);
    void renderWindshieldEffects(QPainter& p, const GameEngine& engine, int w, int h);
    void renderSportPedals(QPainter& p, const GameEngine& engine, int w, int h);
    void renderThirdPersonHUD(QPainter& p, const GameEngine& engine, int w, int h);
    void renderHUD(QPainter& p, const GameEngine& engine, int w, int h);
    void renderSpeedStreaks(QPainter& p, const GameEngine& engine, int w, int h);
    void renderPostFX(QPainter& p, const GameEngine& engine, int w, int h);
    void renderAnnouncements(QPainter& p, int w, int h); // centre banner and ticker (plan G7)
    void renderKerbStreaks(QPainter& p, int w, int h);   // red and white edge streaks on a kerb hit (plan G7)
    qreal m_fovScale = 1.0;
    int m_sceneryDensity = 0; // 0 = full, the shipped look
    int m_drawSegments = 80; // clear-weather road draw distance (plan R9); the default is the shipped distance

    qreal m_cameraHeading = 0;
    qreal m_yawShiftPx = 0; // the forward view swung by the car's heading, set per frame (plan K8)
    qreal m_viewYaw = 0;    // the camera's own heading, easing toward the car's (plan K9)
    qreal m_rainAnimTime = 0;
    qreal m_sideMirrorDepth = 0.0; // > 0 while a side mirror is drawn: a wider view than the rear-view mirror
    qreal m_frameDt = 0.016;  // the last frame time, for render-side smoothing
    qreal m_wheelAngle = 0.0; // the wheel as drawn: it follows the steering a moment late, like a real one
    quint64 m_frameCounter = 0;
    QImage m_postFxOverlay; // cached vignette + colour-grade layer (rebuilt only on resize / time-of-day change)
    qint64 m_postFxKey = -1;
    QImage m_pixelBuffer; // variable retro software rasterizer buffer (1px-6px block scaling)
    QImage m_rearMirrorBuffer;
    QImage m_leftMirrorBuffer;
    QImage m_rightMirrorBuffer;
    bool m_mirrorsInitialized = false;
    QVector<RoadSegment> m_forwardSegments;
    QVector<RoadSegment> m_mirrorSegments;
    // Windshield glass layers (K1). The reflection and the dirt sprite are cached per window size; the dirt level is
    // render-side state: it grows with distance driven, is wiped to 0 at each wiper pass, and is washed down in rain.
    QImage m_glassReflection;   // dash-top reflection and sky shimmer, built once per size
    QImage m_glassDirtScaled;   // the dirt speckle scaled to the window, built once per size
    QSize m_glassLayerSize;
    qreal m_dirt = 0.0;         // 0 clean .. about 0.6 grimy
    qreal m_dirtPrevZ = 0.0;    // worldZ on the last frame, to measure the distance driven
    qreal m_prevWiperDir = 1.0; // wiper direction on the last frame: a flip to +1 means a pass has just finished
    bool m_dirtInit = false;
};

#endif // RASTERRENDERER_H
