#pragma once
// Render-side locomotion of the infantry_kit rigs. All distances are in model pixels unless
// marked world (scaled with the Infantry size setting). No game state, GPU, assets or RNG.

#include "formats/model3d.hpp"
#include "render3d/math3d.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace d2k::render3d {

class InfantryMotion {
public:
    struct Input {
        float x = 0, z = 0, yaw = 0;  // displayed ground position (world), facing clockwise from north, radians
        float scale = 1;
        float halfWidth = 0;          // world pixels each side of the exit, zero on open ground
        float duck = 0;               // room to make under a low opening, in leg lengths
        float crawlScale = 0;         // relative size of a low pose, zero for all other actions
        double time = 0;              // game seconds including the fraction of a tick (holds on pause)
        float frameDt = 0;           // display seconds for estimating the pace
        std::uint32_t key = 0;       // side and slot, for small differences between walkers
        bool walking = false;
        bool bracing = false;  // already taking a stance, before the first active frame
        bool moveTurn = false;  // the simulation steers while the first steps are already under way
        int action = 0;  // 0 for stand and walk, otherwise the frame-map action
        float actionFrame = -1;  // continuous frame in a five-key character action, negative otherwise
    };
    void step(const Input& in, float leg);
    float yaw() const { return yaw_; }
    bool locomotion() const { return last_.action == 0 || last_.crawlScale > 0; }
    bool lowAction() const { return last_.crawlScale > 0 && last_.action == 6; }
    float blend() const { return blend_; }

private:
    friend class InfantryRig;
    Input last_;
    bool valid_ = false;
    float phase_ = 0, weight_ = 0, run_ = 0, yaw_ = 0, turn_ = 0;
    float seed_ = 0, breath_ = 0, rest_ = 0, crawl_ = 0, blinks_ = 0;
    float gather_ = 0;  // weight of the moving crawl, driven by distance since going low
    float pace_ = 0, stride_ = 0, yawRate_ = 0;
    float remaining_ = 0, blend_ = 1, drawnYaw_ = 0;
    float expression_ = 0;  // fade with the body between procedural motion and authored clips
    float plantTransition_ = 0;  // blend duration for a drop, rise or change of stance
    std::vector<Mat4> previous_;  // last drawn joints for a change of action
    struct Contact {
        Vec3 plant, sole;  // start of this step, current centre of the sole (world). y = lift above ground
        Vec3 landing;      // estimated position at the end of the swing
        float plantYaw = 0, yaw = 0, roll = 0;
        float transfer = 0;  // from the last plant to the approaching one
        float first = 0;  // initial support (-1), first swing's starting phase (>0), or a normal stride (0)
    } feet_[2];
    float duck_ = 0, halfWidth_ = 0, release_ = 0;
    double rotorTime_ = 0;
    float rotorPhase_ = 0, rotorSpeed_ = 0;
    float lowering() const;
    int pivot_ = -1;
    float pivotTime_ = 0, plantLead_ = 0;
    void feet(const Input& in, float legWorld, Vec3 delta, float turnAngle, float dt, bool reset);
};

class InfantryRig {
public:
    // Called at model load, before MeshPart::slim drops the vertices. A different rig keeps its frame map.
    bool load(const formats::Model3D& model);
    float legLength() const { return leg_; }
    float underLintel(float height, float scale) const;
    bool canCrawl() const { return !low_.empty(); }
    bool hasWrists() const { return wrists_; }
    bool pairedHands() const { return wrists_ && !freeArms_; }
    bool canBrace() const { return pairedHands() && !braced_.empty(); }
    // Light and trail origin on the last visible pose, in model coordinates.
    bool effectPoint(const InfantryMotion& motion, std::uint32_t key, Vec3& out) const;
    // Append one palette for this draw, shared by the model, its shadow and both stereo views.
    using Ground = std::function<float(float, float)>;
    // For a low action, upperBase points to the shared authored palette, in matrices.
    // A raised path has an edge. Test the whole sole against it separately from the terrain slope.
    void pose(const InfantryMotion& motion, const Ground& ground, std::vector<float>& palette, int upperBase = -1,
              const Ground& paving = {}) const;
    // Pass through a shared clip or blend the visible pose into the next action on a private copy.
    int transition(InfantryMotion& motion, int base, std::vector<float>& palette) const;
    // A thumper lifted clear of the sand. base points to the shared deployment clip.
    int airborne(int base, std::vector<float>& palette, float age) const;

private:
    struct Limb {
        int thigh, shin, foot, arm, forearm, wrist;
        int first;  // thigh, shin and foot are consecutive in joints_
        Vec3 hip, knee, ankle, shoulder, elbow, lowElbow;
        float upper, lower;
        Vec3 armPivot, cuff, hand;  // elbow and wrist at bind, then wrist in the ready pose
        float sleeve, fore;
        Mat4 contact;  // wrist in the carried object's frame
        std::vector<Vec3> tread;  // contact points along the bottom of the boot
    };
    struct Joint {
        int node, parent;
        Vec3 pivot;
    };
    std::vector<Joint> joints_;  // parent first, excluding visibility and effects
    Limb limbs_[2]{};
    int pelvis_ = -1, chest_ = -1, head_ = -1, carry_ = -1, light_ = -1;
    int rotor_ = -1;  // optional spinning cluster, child of the carried prop
    struct FeedLink { int node; Vec3 pin; };
    std::vector<FeedLink> links_;
    void feed(float* palette, float motion) const;
    Vec3 hips_, waist_, neck_, lightPivot_;
    // Pivot between the hands and lateral half-width in the ready pose.
    Vec3 loadCentre_{};
    float loadHalfSpan_ = 0;
    Vec3 tip_{};           // centre of the forward rim at bind
    bool hasTip_ = false;
    Vec3 shoulderRest_{};   // carry pivot in the chest frame for high loads
    bool shoulderLoad_ = false;
    int pulseKey_ = -1;    // single authored cue, or -1 for alternating pulses
    float leg_ = 0, crown_ = 0;
    bool freeArms_ = false, wrists_ = false;
    void gesture(const InfantryMotion& motion, float* palette) const;
    void fitSleeves(InfantryMotion& motion, float* palette) const;
    struct Face {
        int eye[2]{}, upper, lower, brow, jaw, upperLip, lowerLip;
        Vec3 centre[2], hinge;
        float mm = 0;  // model pixels per millimetre, zero if the rig has a rigid head
    } face_{};
    void expression(const InfantryMotion& motion, float* palette) const;
    struct Clearance {
        float hip = 0, knee = 0, toe = 0, restToe = 0, elbow = 0;
    } clearance_;
    void crawl(const InfantryMotion& motion, const Ground& ground, std::vector<float>& palette) const;
    std::vector<float> braced_; // first stance, with the light held off
    std::vector<float> low_;    // extended crawl, with the original hand positions
    std::vector<float> ready_;  // the model's own upper-body pose relative to its chest
};

}  // namespace d2k::render3d
