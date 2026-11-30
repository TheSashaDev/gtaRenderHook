#include "culling_logic.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace entity_culling;

static Snapshot Base() { Snapshot s{}; s.id=1; s.generation=1; s.position={0,20,0}; s.radius=1; s.is_ped=true; s.in_world=true; s.engine_frustum_known=true; s.engine_frustum_visible=true; s.occlusion_candidate=true; return s; }
static Camera Cam() { return Camera{}; }

static void TestHysteresis() {
    Settings cfg{}; cfg.hidden_frames=3; cfg.occlusion_enabled=true;
    Engine e(cfg); Snapshot s=Base(); s.occluded=true;
    assert(e.Evaluate(s,Cam(),1)==Result::CullingCandidate);
    assert(e.Evaluate(s,Cam(),2)==Result::CullingCandidate);
    assert(e.Evaluate(s,Cam(),3)==Result::Culled);
    s.occluded=false; assert(e.Evaluate(s,Cam(),4)==Result::Visible);
}
static void TestSafety() {
    Engine e; Snapshot s=Base(); s.occluded=true;
    bool* flags[] = {&s.player,&s.mission,&s.occupant,&s.physics_active,&s.recently_damaged,&s.transition};
    for (bool* f : flags) { *f=true; assert(e.Evaluate(s,Cam(),1)==Result::Visible); *f=false; }
}
static void TestBudgetFairness() {
    Settings cfg{}; cfg.ray_budget=2; cfg.occlusion_enabled=true; Engine e(cfg); Snapshot a[5]{};
    for (std::size_t i=0;i<5;++i) { a[i]=Base(); a[i].id=i+1; }
    e.BeginFrame(a,5,1); assert(e.RaySelected(1,1,a,5)); assert(e.RaySelected(2,1,a,5));
    e.BeginFrame(a,5,2); assert(e.RaySelected(3,1,a,5)); assert(e.RaySelected(4,1,a,5));
    e.BeginFrame(a,5,3); assert(e.RaySelected(5,1,a,5)); assert(e.RaySelected(1,1,a,5));
}
static void TestShadowMargin() {
    Settings cfg{}; cfg.shadow_distance = 15.0F; Engine e(cfg); Snapshot s=Base();
    s.shadow_candidate = true; s.position = {10.0F, 0.0F, 0.0F}; s.occluded = true;
    // The origin misses a side plane, but PreRender's shadow can still enter view.
    Camera c = Cam(); c.frustum_known = true; c.frustum_normals[0] = {1, 0, 0}; c.frustum_offsets[0] = 1.0F;
    assert(e.Evaluate(s, c, 1) == Result::Visible);
}
static void TestMinimumRadius() {
    Settings cfg{}; cfg.minimum_radius=15.0F; Engine e(cfg); Snapshot s=Base(); s.position={0,10,0}; s.occluded=true;
    assert(e.Evaluate(s,Cam(),1)==Result::Visible);
}
static void TestNaNFailOpen() {
    Engine e; Snapshot s=Base(); s.position.x=std::numeric_limits<float>::quiet_NaN(); s.occluded=true;
    assert(e.Evaluate(s,Cam(),1)==Result::Visible);
    s=Base(); Camera c=Cam(); c.forward.x=std::numeric_limits<float>::infinity(); assert(e.Evaluate(s,c,1)==Result::Visible);
}
int main() { TestHysteresis(); TestSafety(); TestBudgetFairness(); TestShadowMargin(); TestMinimumRadius(); TestNaNFailOpen(); std::cout << "entity culling tests passed\n"; }
