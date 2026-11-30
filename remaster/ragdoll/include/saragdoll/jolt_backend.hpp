#pragma once
#include "saragdoll/backend.hpp"
#include <Jolt/Jolt.h>
#ifndef SARAGDOLL_JOLT_ABI_GUARD
#error "Jolt ABI guard is missing; library and ASI definitions must match"
#endif
static_assert(SARAGDOLL_JOLT_ABI_GUARD == 0x05020000, "Jolt ABI guard mismatch");
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Ragdoll/Ragdoll.h>
#include <Jolt/Skeleton/Skeleton.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystem.h>
#include <algorithm>
#include <cstddef>
#include <cmath>
#include <utility>
#include <vector>
#include <memory>

namespace saragdoll {
class JoltBackend final : public IPhysicsBackend {
  JPH::PhysicsSystem& system_; JPH::TempAllocator* allocator_{}; JPH::JobSystem* jobs_{}; std::vector<JPH::RefConst<JPH::Shape>> shapes_; std::vector<JPH::BodyID> bodies_; std::vector<JPH::TwoBodyConstraint*> constraints_;
  static JPH::Quat q(const Quat& v){return JPH::Quat(v.x,v.y,v.z,v.w);} static Quat q(const JPH::Quat& v){return {v.GetW(),v.GetX(),v.GetY(),v.GetZ()};}
  static JPH::RVec3 p(const Vec3& v){return JPH::RVec3(v.x,v.y,v.z);} static Vec3 p(const JPH::RVec3& v){return {static_cast<float>(v.GetX()),static_cast<float>(v.GetY()),static_cast<float>(v.GetZ())};}
public:
  explicit JoltBackend(JPH::PhysicsSystem& system,JPH::TempAllocator* allocator=nullptr,JPH::JobSystem* jobs=nullptr):system_(system),allocator_(allocator),jobs_(jobs){}
  // The host owns PhysicsSystem, allocator and job system. Remove constraints
  // before bodies and release the raw constraint pointers before system teardown.
  ~JoltBackend() override {
    for (JPH::TwoBodyConstraint*& constraint : constraints_) {
      if (constraint != nullptr) { system_.RemoveConstraint(constraint); constraint = nullptr; }
    }
    for (JPH::BodyID& body : bodies_) {
      if (!body.IsInvalid() && system_.GetBodyInterface().IsAdded(body)) {
        system_.GetBodyInterface().RemoveBody(body);
      }
      if (!body.IsInvalid()) system_.GetBodyInterface().DestroyBody(body);
      body = JPH::BodyID();
    }
  }
  PhysicsShapeId create_shape(const BackendShape& spec) override {
    JPH::RefConst<JPH::Shape> shape;
    if (spec.kind == BackendShapeKind::triangle_mesh &&
        (spec.vertices == nullptr || spec.indices == nullptr || spec.index_count < 3U)) return 0;
    if (spec.kind == BackendShapeKind::capsule &&
        (!std::isfinite(spec.dimensions.x) || !std::isfinite(spec.dimensions.y))) return 0;

    if(spec.kind==BackendShapeKind::capsule){JPH::CapsuleShapeSettings s(std::max(0.001f,spec.dimensions.y*0.5f),std::max(0.001f,spec.dimensions.x));auto result=s.Create();if(result.HasError())return 0;shape=result.Get();}
    else if(spec.kind==BackendShapeKind::sphere){JPH::SphereShapeSettings s(std::max(0.001f,spec.dimensions.x));auto result=s.Create();if(result.HasError())return 0;shape=result.Get();}
    else if(spec.kind==BackendShapeKind::box){JPH::BoxShapeSettings s(JPH::Vec3(std::max(0.001f,spec.dimensions.x*0.5f),std::max(0.001f,spec.dimensions.y*0.5f),std::max(0.001f,spec.dimensions.z*0.5f)));auto result=s.Create();if(result.HasError())return 0;shape=result.Get();}
    else {JPH::VertexList vertices;for(std::size_t i=0;i<spec.vertex_count;++i)vertices.emplace_back(spec.vertices[i].x,spec.vertices[i].y,spec.vertices[i].z);JPH::IndexedTriangleList triangles;for(std::size_t i=0;i+2<spec.index_count;i+=3)triangles.emplace_back(spec.indices[i],spec.indices[i+1],spec.indices[i+2]);JPH::MeshShapeSettings s(std::move(vertices),std::move(triangles));auto result=s.Create();if(result.HasError())return 0;shape=result.Get();}
    if(!shape)return 0;shapes_.push_back(shape);return static_cast<PhysicsShapeId>(shapes_.size());
  }
  PhysicsBodyId create_body(const BackendBody& spec) override {
    if(spec.shape==0||spec.shape>shapes_.size()||!std::isfinite(spec.mass)||spec.mass<=0.0f||
       !finite_quat(spec.rotation))return 0; JPH::BodyCreationSettings s(shapes_[spec.shape-1],p(spec.position),q(spec.rotation),spec.dynamic?JPH::EMotionType::Dynamic:JPH::EMotionType::Static,static_cast<JPH::ObjectLayer>(spec.object_layer)); s.mOverrideMassProperties=JPH::EOverrideMassProperties::MassAndInertiaProvided; s.mMassPropertiesOverride.mMass=spec.mass; s.mMassPropertiesOverride.mInertia=JPH::Mat44::sScale(JPH::Vec3(spec.inertia.m[0][0],spec.inertia.m[1][1],spec.inertia.m[2][2])); const JPH::BodyID id=system_.GetBodyInterface().CreateAndAddBody(s,JPH::EActivation::Activate);if(id.IsInvalid())return 0;bodies_.push_back(id);return static_cast<PhysicsBodyId>(bodies_.size());
  }
  PhysicsConstraintId create_joint(const BackendJoint& spec) override {
    if(spec.parent==0||spec.child==0||spec.parent>bodies_.size()||spec.child>bodies_.size())return 0; JPH::TwoBodyConstraintSettings* settings=nullptr;
    if(spec.kind==BackendJointKind::hinge){auto* h=new JPH::HingeConstraintSettings();h->mSpace=JPH::EConstraintSpace::WorldSpace;h->mPoint1=p(spec.anchor);h->mPoint2=p(spec.anchor);h->mHingeAxis1=JPH::Vec3(spec.axis.x,spec.axis.y,spec.axis.z);h->mHingeAxis2=h->mHingeAxis1;h->mNormalAxis1=JPH::Vec3(spec.plane.x,spec.plane.y,spec.plane.z);h->mNormalAxis2=h->mNormalAxis1;h->mLimitsMin=spec.min_angle;h->mLimitsMax=spec.max_angle;settings=h;}
    else {auto* st=new JPH::SwingTwistConstraintSettings();st->mSpace=JPH::EConstraintSpace::WorldSpace;st->mPosition1=p(spec.anchor);st->mPosition2=p(spec.anchor);st->mTwistAxis1=JPH::Vec3(spec.axis.x,spec.axis.y,spec.axis.z);st->mTwistAxis2=st->mTwistAxis1;st->mPlaneAxis1=JPH::Vec3(spec.plane.x,spec.plane.y,spec.plane.z);st->mPlaneAxis2=st->mPlaneAxis1;st->mNormalHalfConeAngle=spec.swing_normal;st->mPlaneHalfConeAngle=spec.swing_plane;st->mTwistMinAngle=spec.twist_min;st->mTwistMaxAngle=spec.twist_max;settings=st;}
    JPH::TwoBodyConstraint* c=system_.GetBodyInterface().CreateConstraint(settings,bodies_[spec.parent-1],bodies_[spec.child-1]);
    delete settings;
    if(c==nullptr)return 0;
    // A freshly created constraint has refcount 0. ConstraintManager keeps a
    // Ref<Constraint>, so AddConstraint takes the only reference and
    // RemoveConstraint frees it. Never Release() here: that would delete the
    // constraint the manager still points at.
    system_.AddConstraint(c);
    constraints_.push_back(c);
    return static_cast<PhysicsConstraintId>(constraints_.size());
  }
  void destroy_body(PhysicsBodyId id) override{if(id==0||id>bodies_.size())return;auto b=bodies_[id-1];system_.GetBodyInterface().RemoveBody(b);system_.GetBodyInterface().DestroyBody(b);}
  void destroy_joint(PhysicsConstraintId id) override{if(id==0||id>constraints_.size()||constraints_[id-1]==nullptr)return;system_.RemoveConstraint(constraints_[id-1]);constraints_[id-1]=nullptr;}
  void apply_torque(PhysicsBodyId id,Vec3 t) override{if(id==0||id>bodies_.size())return;system_.GetBodyInterface().AddTorque(bodies_[id-1],JPH::Vec3(t.x,t.y,t.z));}
  void step(float dt,int substeps) override { if(allocator_!=nullptr&&jobs_!=nullptr) (void)system_.Update(dt,substeps,allocator_,jobs_); }
  bool read_transform(PhysicsBodyId id,Vec3& pos,Quat& rot)const override{if(id==0||id>bodies_.size())return false;JPH::RVec3 jp;JPH::Quat jq;system_.GetBodyInterface().GetPositionAndRotation(bodies_[id-1],jp,jq);pos=p(jp);rot=q(jq);return true;}
  void write_transform(PhysicsBodyId id,Vec3 pos,Quat rot) override{if(id==0||id>bodies_.size())return;system_.GetBodyInterface().SetPositionAndRotation(bodies_[id-1],p(pos),q(rot),JPH::EActivation::Activate);}
};
}
