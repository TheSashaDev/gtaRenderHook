#pragma once
#include "saragdoll/math.hpp"
#include <cstdint>
#include <cstddef>
namespace saragdoll {
using PhysicsBodyId=std::uint32_t; using PhysicsShapeId=std::uint32_t; using PhysicsConstraintId=std::uint32_t;
enum class BackendShapeKind:std::uint8_t{capsule,box,sphere,triangle_mesh}; enum class BackendJointKind:std::uint8_t{swing_twist,hinge};
struct BackendShape {BackendShapeKind kind{};Vec3 dimensions{};const Vec3* vertices{};std::size_t vertex_count{};const std::uint32_t* indices{};std::size_t index_count{};};
struct BackendBody {PhysicsShapeId shape{};Vec3 position{};Quat rotation{};float mass{1};Mat3 inertia{};bool dynamic{true};std::uint32_t object_layer{1};};
struct BackendJoint {BackendJointKind kind{};PhysicsBodyId parent{},child{};Vec3 anchor{},axis{},plane{};float min_angle{},max_angle{},swing_normal{},swing_plane{},twist_min{},twist_max{};};
class IPhysicsBackend {public:virtual~IPhysicsBackend()=default;virtual PhysicsShapeId create_shape(const BackendShape&)=0;virtual PhysicsBodyId create_body(const BackendBody&)=0;virtual PhysicsConstraintId create_joint(const BackendJoint&)=0;virtual void destroy_body(PhysicsBodyId)=0;virtual void destroy_joint(PhysicsConstraintId)=0;virtual void apply_torque(PhysicsBodyId,Vec3)=0;virtual void step(float,int)=0;virtual bool read_transform(PhysicsBodyId,Vec3&,Quat&)const=0;virtual void write_transform(PhysicsBodyId,Vec3,Quat)=0;};
}
