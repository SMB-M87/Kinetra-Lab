#pragma once

#include "skatepark/rider.h"

#include <kinetra/simulation/quaternion.h>
#include <kinetra/simulation/solid_scene.h>

#include <array>
#include <cstddef>
#include <optional>

namespace skatepark {

enum class Joint {
    pelvis,
    chest,
    neck,
    head,
    left_shoulder,
    left_elbow,
    left_hand,
    right_shoulder,
    right_elbow,
    right_hand,
    left_hip,
    left_knee,
    left_ankle,
    left_toe,
    right_hip,
    right_knee,
    right_ankle,
    right_toe,
    count
};

inline constexpr std::size_t joint_count = static_cast<std::size_t>(Joint::count);

namespace body {

inline constexpr float spine = 0.46f, neck = 0.1f, head = 0.16f;
inline constexpr float shoulder_width = 0.19f, hip_width = 0.1f;
inline constexpr float upper_arm = 0.3f, lower_arm = 0.28f;
inline constexpr float upper_leg = 0.43f, lower_leg = 0.43f;
inline constexpr float foot = 0.2f, ankle_height = 0.08f, toe_height = 0.035f;
inline constexpr float head_radius = 0.11f, pelvis_radius = 0.12f, hand_radius = 0.045f, ankle_radius = 0.05f;

}

struct Limb {
    Joint from, to;
    float from_radius, to_radius;
};

inline constexpr std::array limbs{
    Limb{Joint::pelvis, Joint::chest, body::pelvis_radius, 0.13f},
    Limb{Joint::chest, Joint::neck, 0.08f, 0.055f},
    Limb{Joint::neck, Joint::head, 0.055f, body::head_radius},
    Limb{Joint::left_shoulder, Joint::left_elbow, 0.055f, 0.042f},
    Limb{Joint::left_elbow, Joint::left_hand, 0.042f, body::hand_radius},
    Limb{Joint::right_shoulder, Joint::right_elbow, 0.055f, 0.042f},
    Limb{Joint::right_elbow, Joint::right_hand, 0.042f, body::hand_radius},
    Limb{Joint::left_hip, Joint::left_knee, 0.085f, 0.06f},
    Limb{Joint::left_knee, Joint::left_ankle, 0.06f, body::ankle_radius},
    Limb{Joint::left_ankle, Joint::left_toe, body::ankle_radius, 0.035f},
    Limb{Joint::right_hip, Joint::right_knee, 0.085f, 0.06f},
    Limb{Joint::right_knee, Joint::right_ankle, 0.06f, body::ankle_radius},
    Limb{Joint::right_ankle, Joint::right_toe, body::ankle_radius, 0.035f},
};

enum class Footing { regular, goofy };
enum class Grab { none, nose, tail, toes, heels };

struct RiderMoves {
    Grab grab{Grab::none};
    bool feet_free{};
};

RiderMoves moves_of(const RiderState &ride);

struct RiderPose {
    std::array<kinetra::Vec3, joint_count> joints{};
    kinetra::Quaternion pelvis{}, chest{}, head{};
    std::array<kinetra::Quaternion, 2> feet{};
    bool left_foot_on_board{}, right_foot_on_board{};

    kinetra::Vec3 at(Joint joint) const { return joints[static_cast<std::size_t>(joint)]; }
    friend bool operator==(const RiderPose &, const RiderPose &) = default;
};

kinetra::Vec3 ankle_on_board(Footing footing, bool left_foot);
kinetra::Vec3 grab_place(Footing footing, float travel, Grab grab);

class RiderFigure {
  public:
    RiderFigure(const kinetra::SolidScene &scene, const RiderState &ride, Footing footing = Footing::regular);

    void step(const kinetra::SolidScene &scene, const RiderState &ride, const RiderMoves &moves = {});
    const RiderPose &pose() const { return pose_; }

  private:
    struct Arm {
        kinetra::Vec3 rest{}, hold{};
        float reach{};
    };
    struct Posture {
        float toward{}, pitch{}, sit{}, toe_lean{}, pushing{}, lift{};
        std::array<Arm, 2> arms{};
    };
    struct Aim {
        kinetra::Vec3 pelvis{};
        kinetra::Quaternion pelvis_turn{}, chest_turn{}, head_turn{};
        std::array<kinetra::Vec3, 2> ankles{}, hands{};
        std::array<kinetra::Quaternion, 2> feet{};
    };

    struct Bed {
        Aim aim;
        float heading{}, space{};
    };

    Posture wanted(const RiderState &ride, const RiderMoves &moves) const;
    static void ease(Posture &posture, const Posture &to, float share);
    void feel_the_ground(const kinetra::RollingState &board, float share);
    void follow_push(const RiderState &ride);
    float come_nearer(float seconds);
    Aim fall(const kinetra::SolidScene &scene, const kinetra::RollingState &board);
    Aim get_up(const kinetra::SolidScene &scene, const RiderState &ride);
    Aim riding(const RiderState &ride) const;
    static Aim lying(const kinetra::SolidScene &scene, kinetra::Vec3 from, float heading);
    static kinetra::Pose hips_of(const Aim &aim);
    static kinetra::Pose chest_of(const Aim &aim);
    static kinetra::Vec3 head_from_hips(const Aim &aim);
    static Aim shifted(Aim aim, kinetra::Vec3 by);
    static Aim mixed(const Aim &a, const Aim &b, float share);
    bool strokes(std::size_t foot) const;
    static RiderPose joined(const Aim &aim, std::array<kinetra::Vec3, 2> &elbow_sides);
    static float room(const kinetra::SolidScene &scene, const Aim &aim);
    static Aim on_its_feet(const kinetra::SolidScene &scene, std::optional<kinetra::Vec3> weight, Aim aim,
                           float most);
    static Aim kept_out(const kinetra::SolidScene &scene, kinetra::Vec3 weight, Aim aim, const Aim &before,
                        const Aim &goal);
    static Bed lie_down(const kinetra::SolidScene &scene, kinetra::Vec3 from, float first,
                        const kinetra::Pose *level = nullptr);
    Aim beside(const kinetra::SolidScene &scene, const kinetra::Pose &frame);
    void place();

    Footing footing_;
    Posture coming_, posture_;
    float push_phase_{1}, push_share_{}, push_toward_{1}, off_the_wheels_{};
    bool push_broken_{};
    float way_{1}, heading_{}, turn_wait_{};
    bool was_fallen_{};
    kinetra::Vec3 weight_{}, ground_{0, 0, 1};
    Aim aim_;
    std::array<kinetra::Vec3, 2> elbow_sides_{};
    RiderPose pose_;
};

}
