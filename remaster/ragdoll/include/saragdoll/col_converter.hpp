#pragma once
#include "saragdoll/math.hpp"
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <utility>
namespace saragdoll {
struct ColCompressedVertex {std::int16_t x{},y{},z{};};
struct ColTriangle {std::uint32_t a{},b{},c{};};
struct ColMeshInput {Vec3 origin{},scale{1,1,1};const ColCompressedVertex* vertices{};std::size_t vertex_count{};const ColTriangle* triangles{};std::size_t triangle_count{};};
struct MeshData {std::vector<Vec3> vertices;std::vector<std::uint32_t> indices;};
inline MeshData convert_col_triangle_mesh(const ColMeshInput& in){MeshData out;out.vertices.reserve(in.vertex_count);out.indices.reserve(in.triangle_count*3);for(std::size_t i=0;i<in.vertex_count;++i){const auto& v=in.vertices[i];out.vertices.push_back({in.origin.x+in.scale.x*static_cast<float>(v.x),in.origin.y+in.scale.y*static_cast<float>(v.y),in.origin.z+in.scale.z*static_cast<float>(v.z)});}for(std::size_t i=0;i<in.triangle_count;++i){const auto& t=in.triangles[i];if(t.a<in.vertex_count&&t.b<in.vertex_count&&t.c<in.vertex_count&&t.a!=t.b&&t.b!=t.c&&t.a!=t.c){out.indices.push_back(t.a);out.indices.push_back(t.b);out.indices.push_back(t.c);}}return out;}
struct ColModelKey {std::uint32_t model_id{}; bool operator==(const ColModelKey& o)const{return model_id==o.model_id;}};
struct ColModelKeyHash {std::size_t operator()(ColModelKey k)const{return k.model_id;}};
class ColMeshCache {std::unordered_map<ColModelKey,MeshData,ColModelKeyHash> cache_;
public:const MeshData* find(std::uint32_t id)const{auto i=cache_.find({id});return i==cache_.end()?nullptr:&i->second;}const MeshData& get_or_build(std::uint32_t id,const ColMeshInput& input){auto i=cache_.find({id});if(i!=cache_.end())return i->second;auto result=cache_.emplace(ColModelKey{id},convert_col_triangle_mesh(input));return result.first->second;}void erase(std::uint32_t id){cache_.erase({id});}void clear(){cache_.clear();}std::size_t size()const{return cache_.size();}};
}
