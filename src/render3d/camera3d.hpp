#pragma once
// RTS camera of the 3D mode (docs/3d-mode.md "Camera"): orbits a ground point (the centre of the
// session's 2D view rectangle) at a distance derived from the 2D zoom, with a tilt (0 = straight
// down) and a yaw (0 = north up, clockwise). The session owns the wanted state (CameraPose);
// the camera eases towards it every frame, and picking / projection use the eased state, i.e.
// exactly what is on screen.

#include "render3d/math3d.hpp"

namespace d2k::render3d {

struct CameraPose {
    float cx = 0, cy = 0;  // looked-at ground point, world pixels
    float zoom = 1;        // the 2D zoom: screen pixels per world pixel at the look-at point
    float yaw = 0;         // radians, clockwise from north
    float tilt = 0;        // radians from vertical
};

class Camera3D {
public:
    static constexpr float kFovY = 0.5236f;  // 30 degrees: little perspective distortion
    static constexpr float kDefaultTilt = 0.61f;  // ~35 degrees from vertical (55 from the horizon)
    static constexpr float kMinTilt = 0.0f, kMaxTilt = 1.15f;  // 0 .. ~66 degrees (3D models)
    // Sprite objects (pre-rendered, one view): beyond ~50 degrees the upright billboards read as
    // cards standing on the map; below ~20 the 3D adds nothing over the 2D view.
    static constexpr float kSpriteMinTilt = 0.35f, kSpriteMaxTilt = 0.87f;  // 20 .. 50 degrees

    // "Tilt with zoom" (Settings::tiltWithZoom; Emperor: Battle for Dune): the tilt (radians from vertical) the camera takes
    // at a zoom (screen points per world px): steep zoomed out, towards the horizon zoomed in - a smoothstep over the
    // log of the zoom between kTiltFarZoom and kTiltNearZoom. Pure; the session adds the manual tilt as an offset.
    static constexpr float kTiltFarZoom = 0.5f, kTiltNearZoom = 6.0f;
    static constexpr float kTiltFar = 0.52f, kTiltNear = 1.08f;  // ~30 degrees .. ~62 degrees from vertical
    static float tiltForZoom(float zoom);

    void setViewport(int w, int h) { vw_ = w; vh_ = h; }
    int viewW() const { return vw_; }
    int viewH() const { return vh_; }
    // Moves the shown pose towards `want` (time constant ~0.1 s; snap: jump there) and rebuilds
    // the matrices. groundY: terrain height under the look-at point (eased too).
    void update(const CameraPose& want, float groundY, float dt, bool snap);
    // Screen shake (world px added to the look-at point after the easing; Modern effects).
    void setShake(float x, float y) { shakeX_ = x; shakeY_ = y; }

    const CameraPose& pose() const { return cur_; }
    const Mat4& viewProj() const { return viewProj_; }
    const Vec3& eye() const { return eye_; }
    const Vec3& forward() const { return fwd_; }   // view direction
    const Vec3& right() const { return right_; }   // screen right in the world
    const Vec3& up() const { return up_; }         // screen up in the world
    float distance() const { return dist_; }
    // The (eased) terrain height under the look-at point the camera orbits.
    float groundY() const { return groundY_; }
    float eyeAboveGround() const { return eyeAbove_; }  // the eye's height over groundY (exact: not eye.y - groundY)
    // Screen pixels per world pixel at view depth `depth` (distance along forward()).
    float pixelsPerUnit(float depth) const { return depth > 1e-3f ? projScale_ / depth : projScale_; }
    float depthOf(const Vec3& p) const { return dot(p - eye_, fwd_); }

    // World point -> view pixels (origin top-left of the 3D view). False behind the camera.
    bool project(const Vec3& p, float& sx, float& sy) const;
    // View pixel -> world ray (origin at the eye, unit direction).
    void ray(float sx, float sy, Vec3& origin, Vec3& dir) const;
    // View pixel -> world point (x, z) on the flat ground plane through the look-at point (the
    // eased terrain height there), for the minimap footprint. A ray that misses the ground or
    // meets it beyond the far plane stops at the far plane's depth (then dropped onto the plane),
    // so a view near the horizon gives a large but finite polygon. Translation invariant: moving
    // the look-at moves every point by the same amount.
    void groundPoint(float sx, float sy, float& wx, float& wz) const;
    float farDepth() const { return dist_ * 12.0f; }

    // Stereo: one eye of a parallel-axis pair around this (centre) camera. The eye sits `offset` world px along
    // right() (negative: the left eye) with the same forward / right / up, so every view depth (depthOf), every
    // pixelsPerUnit and the vertical screen position are those of the centre camera; its projection is off-axis
    // (an asymmetric frustum) so that the plane `convergence` world px ahead (view depth) shows at the same screen
    // point in both eyes. A point at view depth d moves by pixelsPerUnit(1) * offset * (1 / convergence - 1 / d)
    // view px (behind the plane: away from the nose), so the centre camera's picture point is the eyes' midpoint.
    // A snapshot for drawing, never update()d (update() rebuilds a centre camera); offset 0: an exact copy.
    Camera3D eyeCamera(float offset, float convergence) const;
    // The same from the stereo settings (Settings: Eye separation, Convergence; World scale: the command line):
    //   separation   scales the eyes' distance (interaxial) linearly: B = kStereoBaseline * distance() * separation /
    //                worldScale - 0.5 (50 %, the default) = 3 % of the camera distance. 0: both eyes the centre camera
    //                (a flat picture in the stereo format). It follows the zoom (the camera distance) and does not
    //                depend on the view's aspect.
    //   worldScale   divides it (2 = half: a bigger-feeling world, less depth; 0.5 = a miniature).
    //   convergenceK the zero-parallax (screen-depth) plane in camera distances (1 = the look-at point: the ground in
    //                the middle of the view at screen depth), moved by the projections' shift alone: the eyes' distance
    //                and the relative parallax of any two points stay.
    // side -1 left, +1 right. separation or worldScale <= 0: no distance (the centre camera).
    static constexpr float kStereoBaseline = 0.06f;
    Camera3D stereoEye(int side, float separation, float worldScale, float convergenceK) const;
    // The distance between the two eyes (world px): kStereoBaseline * distance() * separation / worldScale.
    float interaxial(float separation, float worldScale) const {
        return separation > 0 && worldScale > 0 ? kStereoBaseline * dist_ * separation / worldScale : 0.0f;
    }
    // Each eye's shift of a point at infinity from the centre camera's picture, in NDC x (= the pair's parallax there
    // as a fraction of the view width): proj(0, 0) * interaxial / 2 / (convergenceK * distance()).
    float farParallax(float separation, float worldScale, float convergenceK) const;
    float eyeOffset() const { return eyeOffset_; }    // world px along right() from the centre camera (0: mono)
    float ndcShiftX() const { return ndcShiftX_; }    // the projection's x shift: proj(0, 2) (0: a symmetric frustum)

private:
    void rebuild();
    int vw_ = 1, vh_ = 1;
    CameraPose cur_;
    float groundY_ = 0;
    float eyeAbove_ = 0;
    float shakeX_ = 0, shakeY_ = 0;
    bool init_ = false;
    Mat4 view_, proj_, viewProj_;
    Vec3 eye_, fwd_, right_, up_;
    float dist_ = 1000, projScale_ = 1;
    float eyeOffset_ = 0, ndcShiftX_ = 0;  // stereo eye (eyeCamera); rebuild() makes a centre camera
};

}  // namespace d2k::render3d
