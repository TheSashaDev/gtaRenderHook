#pragma once
// Process-global Jolt setup for the ASI host. Call once before constructing
// PhysicsSystem; destroy all PhysicsSystem/Backend objects before shutdown.
#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/Memory.h>
#include <Jolt/RegisterTypes.h>
#include <cassert>
namespace saragdoll {
inline bool initialize_jolt() {
  JPH::RegisterDefaultAllocator();
  if (JPH::Factory::sInstance != nullptr) return false;
  JPH::Factory::sInstance = new JPH::Factory();
  JPH::RegisterTypes();
  assert(JPH::VerifyJoltVersionID());
  return JPH::VerifyJoltVersionID();
}
inline void shutdown_jolt() {
  // No Jolt object (especially PhysicsSystem, Shape or Constraint) may live
  // past this call: their RTTI and allocator hooks are process globals.
  if (JPH::Factory::sInstance == nullptr) return;
  JPH::UnregisterTypes();
  delete JPH::Factory::sInstance;
  JPH::Factory::sInstance = nullptr;
}
}
