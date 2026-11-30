#ifndef RASTERASSETS_H
#define RASTERASSETS_H

#include <QImage>
#include <QPainter>
#include <QVector>
#include <QMap>
#include <QString>
#include "GameTypes.h"

class RasterAssets {
public:
    static RasterAssets& instance();

    void initialize();
    // Wall-clock time the last initialize() took, for the benchmark CSV (plan R3).
    static qint64 lastInitMs();

    // Cockpit & Dashboard raster images
    const QImage& getDashboard() const { return m_dashboard; }
    const QImage& getSteeringWheel() const { return m_steeringWheel; }
    const QImage& getRearviewMirrorFrame() const { return m_mirrorFrame; }
    const QImage& getSideMirrorLeft() const { return m_sideMirrorLeft; }
    const QImage& getSideMirrorRight() const { return m_sideMirrorRight; }
    const QImage& getSideGlassOverlay() const { return m_sideGlassOverlay; }
    const QImage& getLeftCockpitPOV() const { return m_leftCockpitPOV; }
    const QImage& getRightCockpitPOV() const { return m_rightCockpitPOV; }
    const QImage& getRearCockpitView() const { return m_rearCockpitView; }

    const QImage& getGaugeDialSpeed(bool night = false) const { return night ? m_gaugeDialSpeedNight : m_gaugeDialSpeed; }
    const QImage& getGaugeDialRpm(bool night = false) const { return night ? m_gaugeDialRpmNight : m_gaugeDialRpm; }
    const QImage& getNeedle() const { return m_needle; }
    // Windshield damage: three cumulative stages (0 light, 1 medium, 2 heavy) from one fixed seeded set of crack lines, and a
    // small star crack for the collision flash. Built once, so they never flicker.
    const QImage& getWindshieldCrack(int stage) const { return m_windshieldCracks[qBound(0, stage, 2)]; }
    const QImage& getWindshieldStarCrack() const { return m_windshieldStarCrack; }
    // Seeded grime speckle over the whole 1280 x 720 dash frame (the glass part is what gets drawn).
    const QImage& getGlassDirt() const { return m_glassDirt; }
    const QImage& getHeadlightBeam() const { return m_headlightBeam; }
    const QImage& getWiperBlade() const { return m_wiperBlade; }
    const QImage& getSunGlare() const { return m_sunGlare; }

    // Road & Environment raster textures
    const QImage& getBackdrop(TrackTheme theme, TimeOfDay tod = TIME_SUNSET) const;
    const QImage& getScenery(SceneryType type) const;
    const QImage& getVehicle(VehicleType type, bool rearView, bool brakeLights, bool turnLeft, bool turnRight) const;
    const QImage& getVehicleSide(VehicleType type, bool facingLeft) const;
    const QImage& getAsphaltTexture() const { return m_asphaltTex; }
    const QImage& getGrassTexture(TrackTheme theme) const;

private:
    RasterAssets();
    ~RasterAssets() = default;

    void generateCockpitAssets();
    void generateSteeringWheel();
    void generateSideMirrors();
    void generateSideGlass();
    void generateSidePOVs();
    void generateRearCockpit();
    void generateGauges();
    void generateBackdrops();
    void generateSceneryAssets();
    void generateVehicles();
    void generateSideVehicles();
    void generateTextures();
    void generateCrackTexture();
    void generateGlassDirt();
    void generateHeadlightBeam();
    void generateWiperAndGlare();

    // Pure raster procedural generation helpers
    QImage createBackdropSunset();
    QImage createBackdropDay();
    QImage createBackdropNight();
    QImage createBackdropAlpine(TimeOfDay tod);
    QImage createBackdropNeon();
    QImage createBackdropRedRock(TimeOfDay tod);

    QImage createVehicleSprite(VehicleType type, bool rearView, bool brakeLights, bool turnLeft, bool turnRight);
    QImage createSideVehicleSprite(VehicleType type, bool facingLeft);

    QImage m_dashboard;
    QImage m_steeringWheel;
    QImage m_mirrorFrame;
    QImage m_sideMirrorLeft;
    QImage m_sideMirrorRight;
    QImage m_sideGlassOverlay;
    QImage m_leftCockpitPOV;
    QImage m_rightCockpitPOV;
    QImage m_rearCockpitView;
    QImage m_gaugeDialSpeed;
    QImage m_gaugeDialSpeedNight;
    QImage m_gaugeDialRpm;
    QImage m_gaugeDialRpmNight;
    QImage m_needle;
    QImage m_windshieldCracks[3];
    QImage m_windshieldStarCrack;
    QImage m_glassDirt;
    QImage m_headlightBeam;
    QImage m_wiperBlade;
    QImage m_sunGlare;
    QImage m_asphaltTex;
    QImage m_grassSunsetTex;
    QImage m_grassAlpineTex;
    QImage m_grassNeonTex;
    QImage m_grassDesertTex;

    // Key: (int)theme * 10 + (int)tod
    QMap<int, QImage> m_backdrops;
    QMap<SceneryType, QImage> m_scenery;
    // Key: vehicleType*1000 + rearView*100 + brakeLights*10 + (turnLeft ? 1 : (turnRight ? 2 : 0))
    QMap<int, QImage> m_vehicleSprites;
    // Key: (int)vehicleType * 10 + (facingLeft ? 1 : 0)
    QMap<int, QImage> m_vehicleSideSprites;
};

#endif // RASTERASSETS_H
