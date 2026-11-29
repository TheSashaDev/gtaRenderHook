#pragma once
#include <cmath>
#include "saik/saik.hpp"
namespace pose_space {
using Vec3 = saik::Vec3;
struct Mat34 { Vec3 right{1,0,0}; Vec3 up{0,1,0}; Vec3 at{0,0,1}; Vec3 pos{}; };
inline bool finite(const Mat34& m) noexcept { return saik::IsFinite(m.right)&&saik::IsFinite(m.up)&&saik::IsFinite(m.at)&&saik::IsFinite(m.pos); }
inline Vec3 vector(const Mat34& m, const Vec3& v) noexcept { return m.right*v.x+m.up*v.y+m.at*v.z; }
inline Vec3 point(const Mat34& m, const Vec3& v) noexcept { return vector(m,v)+m.pos; }
inline saik::Quat rotation(const Mat34& m) noexcept { return saik::FromColumns(m.right,m.up,m.at); }
inline Mat34 compose(const Mat34& parent, const Mat34& local) noexcept {
    const saik::Quat parentQ=rotation(parent), localQ=rotation(local);
    Mat34 out; saik::ToColumns(saik::Normalize(parentQ*localQ),out.right,out.up,out.at);
    out.pos=parent.pos+saik::Rotate(parentQ,local.pos); return out;
}
inline Mat34 inverseOrthonormal(const Mat34& world) noexcept {
    const saik::Quat inv=saik::Conjugate(rotation(world));
    Mat34 out; saik::ToColumns(inv,out.right,out.up,out.at); out.pos=saik::Rotate(inv,-world.pos); return out;
}
// Rw HAnim's array is world/LTM in SA (0x3000 flags). This is the exact
// parent-relative operation used for an RW column matrix.
inline Mat34 relative(const Mat34& parent, const Mat34& child) noexcept {
    return compose(inverseOrthonormal(parent),child);
}
inline Vec3 toWorldPoint(const Mat34& rootLtm, const Vec3& local) noexcept { return point(rootLtm,local); }
inline Vec3 toMatrixPoint(const Mat34& rootLtm, const Vec3& world) noexcept {
    return point(inverseOrthonormal(rootLtm),world);
}
inline void stripRootMotion(Mat34& root, const Mat34& vanillaRoot) noexcept {
    root.pos=vanillaRoot.pos; root.right=vanillaRoot.right; root.up=vanillaRoot.up; root.at=vanillaRoot.at;
}
}
