#include "render3d/camera3d.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render3d {

float Camera3D::tiltForZoom(float zoom) {
    const float u = std::clamp(std::log(std::max(zoom, 1e-3f) / kTiltFarZoom) / std::log(kTiltNearZoom / kTiltFarZoom), 0.0f, 1.0f);
    const float s = u * u * (3.0f - 2.0f * u);
    return kTiltFar + (kTiltNear - kTiltFar) * s;
}

void Camera3D::update(const CameraPose& want, float groundY, float dt, bool snap) {
    if (!init_ || snap) {
        cur_ = want;
        groundY_ = groundY;
        init_ = true;
    } else {
        // Exponential easing: frame-rate independent.
        const float kPos = 1.0f - std::exp(-dt / 0.06f), kRot = 1.0f - std::exp(-dt / 0.09f);
        cur_.cx += (want.cx - cur_.cx) * kPos;
        cur_.cy += (want.cy - cur_.cy) * kPos;
        cur_.zoom *= std::pow(want.zoom / cur_.zoom, kRot);
        float dy = std::remainder(want.yaw - cur_.yaw, 2 * kPi);
        cur_.yaw += dy * kRot;
        cur_.tilt += (want.tilt - cur_.tilt) * kRot;
        groundY_ += (groundY - groundY_) * (1.0f - std::exp(-dt / 0.25f));
        // Close enough: settle exactly (keeps screenshots / picking stable).
        if (std::abs(want.cx - cur_.cx) < 0.01f && std::abs(want.cy - cur_.cy) < 0.01f) { cur_.cx = want.cx; cur_.cy = want.cy; }
        if (std::abs(want.zoom / cur_.zoom - 1) < 1e-4f) cur_.zoom = want.zoom;
        if (std::abs(dy) < 1e-4f) cur_.yaw = want.yaw;
        if (std::abs(want.tilt - cur_.tilt) < 1e-4f) cur_.tilt = want.tilt;
    }
    rebuild();
}

void Camera3D::rebuild() {
    const float aspect = float(vw_) / float(std::max(1, vh_));
    const float halfTan = std::tan(kFovY * 0.5f);
    // The 2D zoom shows viewH / zoom world pixels vertically; the same at the look-at point.
    dist_ = (float(vh_) / cur_.zoom * 0.5f) / halfTan;
    projScale_ = (float(vh_) * 0.5f) / halfTan;
    const float tilt = std::clamp(cur_.tilt, kMinTilt, kMaxTilt);
    const Vec3 target{cur_.cx + shakeX_, groundY_, cur_.cy + shakeY_};
    // Screen-up direction on the ground: north (-Z) turned clockwise by yaw.
    const Vec3 ground{std::sin(cur_.yaw), 0, -std::cos(cur_.yaw)};
    eyeAbove_ = std::cos(tilt) * dist_;
    eye_ = target + Vec3{0, std::cos(tilt), 0} * dist_ - ground * (std::sin(tilt) * dist_);
    view_ = lookAt(eye_, target, ground);
    // Near / far planes: generous for the low tilts, tight enough for a 24-bit-ish precision.
    proj_ = perspective(kFovY, aspect, dist_ * 0.05f, farDepth());
    viewProj_ = proj_ * view_;
    fwd_ = normalize(target - eye_);
    right_ = normalize(cross(fwd_, ground));
    up_ = cross(right_, fwd_);
    eyeOffset_ = ndcShiftX_ = 0;
}

Camera3D Camera3D::eyeCamera(float offset, float convergence) const {
    Camera3D c = *this;
    if (offset == 0.0f) return c;
    const float C = std::max(convergence, dist_ * 0.05f);  // (not nearer than the near plane)
    c.eyeOffset_ = eyeOffset_ + offset;
    c.eye_ = eye_ + right_ * offset;
    // The view's rows are right, up and -forward (lookAt): moving the eye along right changes only the x
    // translation (right is unit and orthogonal to up / forward) - exact, no lookAt rebuilt from rounded vectors.
    c.view_.at(0, 3) -= offset;
    // Off-axis: x_ndc = proj(0,0) * x_view / d - proj(0,2) at view depth d (clip w = d). A point on the centre axis at
    // depth C is at x_view = -offset in this eye: proj(0,2) = -proj(0,0) * offset / C puts it at x_ndc = 0.
    c.ndcShiftX_ = ndcShiftX_ - proj_.at(0, 0) * offset / C;
    c.proj_.at(0, 2) = c.ndcShiftX_;
    c.viewProj_ = c.proj_ * c.view_;
    return c;
}

float Camera3D::farParallax(float separation, float worldScale, float convergenceK) const {
    const float c = convergenceK * dist_;
    return c > 0 ? proj_.at(0, 0) * 0.5f * interaxial(separation, worldScale) / c : 0.0f;
}

Camera3D Camera3D::stereoEye(int side, float separation, float worldScale, float convergenceK) const {
    const float half = 0.5f * interaxial(separation, worldScale);
    return eyeCamera(side < 0 ? -half : side > 0 ? half : 0.0f, convergenceK * dist_);
}

bool Camera3D::project(const Vec3& p, float& sx, float& sy) const {
    const Vec4 c = viewProj_ * Vec4{p.x, p.y, p.z, 1};
    if (c.w <= 1e-4f) return false;
    sx = (c.x / c.w * 0.5f + 0.5f) * float(vw_);
    sy = (0.5f - c.y / c.w * 0.5f) * float(vh_);
    return true;
}

void Camera3D::ray(float sx, float sy, Vec3& origin, Vec3& dir) const {
    const float halfTan = std::tan(kFovY * 0.5f);
    const float aspect = float(vw_) / float(std::max(1, vh_));
    const float nx = (sx / float(vw_)) * 2 - 1, ny = 1 - (sy / float(vh_)) * 2;
    origin = eye_;
    // (a stereo eye: the off-axis projection's shift; 0 for the centre camera)
    dir = normalize(fwd_ + right_ * ((nx + ndcShiftX_) * halfTan * aspect) + up_ * (ny * halfTan));
}

void Camera3D::groundPoint(float sx, float sy, float& wx, float& wz) const {
    Vec3 o, d;
    ray(sx, sy, o, d);
    const float planeY = eye_.y + fwd_.y * dist_;  // the look-at point's height
    const float along = std::max(1e-4f, dot(d, fwd_));
    float t = farDepth() / along;
    if (d.y < -1e-6f) t = std::min(t, (planeY - o.y) / d.y);
    wx = o.x + d.x * t;
    wz = o.z + d.z * t;
}

}  // namespace d2k::render3d
