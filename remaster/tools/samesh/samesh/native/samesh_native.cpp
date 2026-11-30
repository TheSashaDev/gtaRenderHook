#include "samesh_native.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <exception>
#include <cstring>
#include <limits>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {
thread_local std::string g_error;
struct V3 { double x, y, z; V3 operator+(const V3&o)const{return{x+o.x,y+o.y,z+o.z};} V3 operator-(const V3&o)const{return{x-o.x,y-o.y,z-o.z};} V3 operator*(double s)const{return{x*s,y*s,z*s};} };
static V3 cross3(V3 a,V3 b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static double dot3(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static double len3(V3 a){return std::sqrt(dot3(a,a));}
struct Q { double a[4][4]; Q(){std::memset(a,0,sizeof(a));} Q& operator+=(const Q&o){for(int i=0;i<4;++i)for(int j=0;j<4;++j)a[i][j]+=o.a[i][j];return *this;} };
struct Face { uint32_t v[3]; bool alive; };
struct Edge { uint32_t a,b; int count; uint64_t version; double cost; V3 p; };
struct Candidate { double cost; uint64_t key; uint64_t version; uint32_t eid; };
struct Cmp { bool operator()(const Candidate&a,const Candidate&b) const { if(a.cost!=b.cost)return a.cost>b.cost; if(a.key!=b.key)return a.key>b.key; if(a.version!=b.version)return a.version>b.version; return a.eid>b.eid; } };
static uint64_t ekey(uint32_t a,uint32_t b){ if(a>b)std::swap(a,b); return (uint64_t(a)<<32)|uint64_t(b); }
static bool finite3(V3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
static double qeval(const Q&q,V3 p){double h[4]={p.x,p.y,p.z,1};double s=0;for(int i=0;i<4;++i)for(int j=0;j<4;++j)s+=h[i]*q.a[i][j]*h[j];return s;}
static void min_edge(const Q&q0,const Q&q1,V3 a,V3 b,double&cost,V3&out){Q q=q0;q+=q1;double A[3][3],r[3];for(int i=0;i<3;++i){r[i]=-q.a[i][3];for(int j=0;j<3;++j)A[i][j]=q.a[i][j];}double d=A[0][0]*(A[1][1]*A[2][2]-A[1][2]*A[2][1])-A[0][1]*(A[1][0]*A[2][2]-A[1][2]*A[2][0])+A[0][2]*(A[1][0]*A[2][1]-A[1][1]*A[2][0]);double scale=1;for(int i=0;i<3;++i)for(int j=0;j<3;++j)scale=std::max(scale,std::abs(A[i][j]));out=(a+b)*0.5; if(std::abs(d)>1e-12*scale*scale*scale){double m[3][3]={{A[1][1]*A[2][2]-A[1][2]*A[2][1],A[0][2]*A[2][1]-A[0][1]*A[2][2],A[0][1]*A[1][2]-A[0][2]*A[1][1]},{A[1][2]*A[2][0]-A[1][0]*A[2][2],A[0][0]*A[2][2]-A[0][2]*A[2][0],A[0][2]*A[1][0]-A[0][0]*A[1][2]},{A[1][0]*A[2][1]-A[1][1]*A[2][0],A[0][1]*A[2][0]-A[0][0]*A[2][1],A[0][0]*A[1][1]-A[0][1]*A[1][0]}};V3 z{0,0,0};for(int i=0;i<3;++i){double s=m[i][0]*r[0]+m[i][1]*r[1]+m[i][2]*r[2];if(i==0)z.x=s/d;if(i==1)z.y=s/d;if(i==2)z.z=s/d;}if(finite3(z))out=z;}cost=qeval(q,out);}
static V3 face_normal(const Face&f,const std::vector<V3>&p){return cross3(p[f.v[1]]-p[f.v[0]],p[f.v[2]]-p[f.v[0]]);}
static int bad_face(const Face&f){return f.v[0]==f.v[1]||f.v[1]==f.v[2]||f.v[0]==f.v[2];}
static int64_t seam_quant(double x,int digits){double s=digits==6?1000000.0:100000.0; return static_cast<int64_t>(std::llround(x*s));}
}
extern "C" const char *samesh_last_error(void){return g_error.c_str();}
extern "C" int samesh_simplify(const float *pos,uint32_t vcount,const uint32_t *idx,uint32_t icount,const float *uv,const float *normals,uint32_t target_tris,uint32_t flags,float max_error,uint32_t *out_idx,uint32_t *out_icount,float *out_pos,float *out_uv,float *out_normals,float *out_error){
 try {
  g_error.clear(); if(!pos||(!idx&&icount>0)||(!out_idx&&icount>0)||!out_icount||!out_pos||!out_error){g_error="null argument";return 1;} if(icount%3!=0){g_error="index count is not a multiple of three";return 2;} if(icount>0){if(vcount==0){g_error="triangle index out of range";return 3;}for(uint32_t i=0;i<icount;++i)if(idx[i]>=vcount){g_error="triangle index out of range";return 3;}}
  if(static_cast<uint64_t>(icount)>static_cast<uint64_t>(SIZE_MAX)/sizeof(uint32_t)){g_error="index buffer size overflow";return 4;}
  const uint32_t nfaces=icount/3; std::vector<V3> p(vcount); for(uint32_t i=0;i<vcount;++i)p[i]={pos[static_cast<size_t>(3)*i],pos[static_cast<size_t>(3)*i+1],pos[static_cast<size_t>(3)*i+2]};
  std::vector<V3> uvv,nn; if(uv)uvv.resize(vcount);if(normals)nn.resize(vcount);for(uint32_t i=0;i<vcount;++i){if(uv)uvv[i]={uv[static_cast<size_t>(2)*i],uv[static_cast<size_t>(2)*i+1],0};if(normals)nn[i]={normals[static_cast<size_t>(3)*i],normals[static_cast<size_t>(3)*i+1],normals[static_cast<size_t>(3)*i+2]};}
  if(target_tris>=nfaces){for(uint32_t i=0;i<icount;++i)out_idx[i]=idx[i];*out_icount=icount;for(uint32_t i=0;i<vcount;++i){out_pos[static_cast<size_t>(3)*i]=pos[static_cast<size_t>(3)*i];out_pos[static_cast<size_t>(3)*i+1]=pos[static_cast<size_t>(3)*i+1];out_pos[static_cast<size_t>(3)*i+2]=pos[static_cast<size_t>(3)*i+2];if(uv&&out_uv){out_uv[static_cast<size_t>(2)*i]=uv[static_cast<size_t>(2)*i];out_uv[static_cast<size_t>(2)*i+1]=uv[static_cast<size_t>(2)*i+1];}if(normals&&out_normals){out_normals[static_cast<size_t>(3)*i]=normals[static_cast<size_t>(3)*i];out_normals[static_cast<size_t>(3)*i+1]=normals[static_cast<size_t>(3)*i+1];out_normals[static_cast<size_t>(3)*i+2]=normals[static_cast<size_t>(3)*i+2];}}*out_error=0;return 0;}
  std::vector<Face> fs;fs.reserve(nfaces);std::vector<Q> qs(vcount);std::unordered_map<uint64_t,uint32_t> emap;std::vector<Edge> es;std::vector<std::unordered_set<uint32_t>> vf(vcount);std::vector<uint8_t> alive_v(vcount,1), seam(vcount,0), locked(vcount,0); uint32_t count=0;
  for(uint32_t i=0;i<nfaces;++i){Face f{{idx[static_cast<size_t>(3)*i],idx[static_cast<size_t>(3)*i+1],idx[static_cast<size_t>(3)*i+2]},true};if(bad_face(f)){f.alive=false;}else{V3 n=face_normal(f,p);double ln=len3(n);if(ln>1e-15){double d=-dot3(n,p[f.v[0]])/ln;n=n*(1.0/ln);double h[4]={n.x,n.y,n.z,d};for(int a=0;a<4;++a)for(int b=0;b<4;++b)qs[f.v[0]].a[a][b]+=h[a]*h[b];for(int k=1;k<3;++k)for(int a=0;a<4;++a)for(int b=0;b<4;++b)qs[f.v[k]].a[a][b]+=h[a]*h[b];}++count;for(int k=0;k<3;++k)vf[f.v[k]].insert(i);}fs.push_back(f);}
  /* Initial edge map and incidence counts. */
  auto add_edge=[&](uint32_t a,uint32_t b){uint64_t k=ekey(a,b);auto it=emap.find(k);if(it==emap.end()){uint32_t id=static_cast<uint32_t>(es.size());emap.emplace(k,id);es.push_back({std::min(a,b),std::max(a,b),1,0,std::numeric_limits<double>::infinity(),{0,0,0}});}else ++es[it->second].count;};
  for(uint32_t i=0;i<nfaces;++i)if(fs[i].alive){add_edge(fs[i].v[0],fs[i].v[1]);add_edge(fs[i].v[1],fs[i].v[2]);add_edge(fs[i].v[2],fs[i].v[0]);}
  for(const Edge&e:es)if(e.count==1){locked[e.a]=locked[e.b]=static_cast<uint8_t>((flags&1U)!=0);}
  /* Attribute seams use the same rounded comparisons as Python. */
  if(uv||normals){std::unordered_map<std::string,std::vector<uint32_t>> groups;for(uint32_t i=0;i<vcount;++i){std::string k; k.reserve(64);k.append(std::to_string(seam_quant(p[i].x,7)));k.push_back(',');k.append(std::to_string(seam_quant(p[i].y,7)));k.push_back(',');k.append(std::to_string(seam_quant(p[i].z,7)));groups[k].push_back(i);}for(auto &g:groups){std::unordered_set<std::string> ats;for(uint32_t i:g.second){std::string a;if(uv){a+=std::to_string(seam_quant(uvv[i].x,6));a.push_back(',');a+=std::to_string(seam_quant(uvv[i].y,6));}if(normals){a.push_back(';');a+=std::to_string(seam_quant(nn[i].x,5));a.push_back(',');a+=std::to_string(seam_quant(nn[i].y,5));a.push_back(',');a+=std::to_string(seam_quant(nn[i].z,5));}ats.insert(a);}if(ats.size()>1)for(uint32_t i:g.second)seam[i]=1;}}
  std::priority_queue<Candidate,std::vector<Candidate>,Cmp> heap;
  auto recost=[&](uint32_t id){Edge&e=es[id];if(e.count<=0||!alive_v[e.a]||!alive_v[e.b])return;min_edge(qs[e.a],qs[e.b],p[e.a],p[e.b],e.cost,e.p);heap.push({e.cost,ekey(e.a,e.b),e.version,id});};
  for(uint32_t i=0;i<es.size();++i)recost(i);
  auto update_edge=[&](uint32_t a,uint32_t b,int delta){if(a>b)std::swap(a,b);uint64_t k=ekey(a,b);auto it=emap.find(k);uint32_t id;if(it==emap.end()){id=static_cast<uint32_t>(es.size());emap.emplace(k,id);es.push_back({a,b,0,0,std::numeric_limits<double>::infinity(),{0,0,0}});}else id=it->second;es[id].count+=delta;return id;};
  double last=0;uint32_t target=target_tris;const bool use_error=std::isfinite(max_error);std::unordered_set<uint64_t> blocked;
  while(count>target){if(heap.empty())break;Candidate c=heap.top();heap.pop();if(c.eid>=es.size())continue;Edge&e=es[c.eid];if(c.version!=e.version||e.count<=0||!alive_v[e.a]||!alive_v[e.b])continue;uint32_t a=e.a,b=e.b;if(seam[a]||seam[b]||locked[a]||locked[b]||blocked.count(ekey(a,b))){blocked.insert(ekey(a,b));++e.version;continue;}if(use_error&&c.cost>double(max_error))break;std::vector<uint32_t> ids;ids.reserve(vf[a].size()+vf[b].size());for(uint32_t f:vf[a])if(fs[f].alive)ids.push_back(f);for(uint32_t f:vf[b])if(fs[f].alive&&std::find(ids.begin(),ids.end(),f)==ids.end())ids.push_back(f);std::sort(ids.begin(),ids.end());
    V3 cand=e.p; std::vector<Face> old;old.reserve(ids.size());for(uint32_t fi:ids)old.push_back(fs[fi]);auto check=[&](V3 z){for(size_t ii=0;ii<ids.size();++ii){Face nf=old[ii];for(int k=0;k<3;++k)if(nf.v[k]==b)nf.v[k]=a;V3 on=face_normal(old[ii],p);if(bad_face(nf))continue;V3 pp[3]={p[nf.v[0]],p[nf.v[1]],p[nf.v[2]]};for(int k=0;k<3;++k)if(nf.v[k]==a)pp[k]=z;V3 newn=cross3(pp[1]-pp[0],pp[2]-pp[0]);if(dot3(on,newn)<-1e-12)return false;if(normals){V3 av=(nn[nf.v[0]]+nn[nf.v[1]]+nn[nf.v[2]])*(1.0/3.0);if(len3(av)>0&&dot3(newn,av)<0)return false;}}return true;};
    if(!check(cand)){V3 choices[3]={p[a],p[b],(p[a]+p[b])*0.5};bool ok=false;for(const V3&z:choices)if(check(z)){cand=z;ok=true;break;}if(!ok){blocked.insert(ekey(a,b));++e.version;continue;}}
    std::unordered_set<uint32_t> touched;for(uint32_t fi:ids){Face&f=fs[fi];if(!f.alive)continue;for(int k=0;k<3;++k)if(f.v[k]==b)f.v[k]=a;for(int k=0;k<3;++k)vf[f.v[k]].insert(fi);touched.insert(fi);}p[a]=cand;if(uv)uvv[a]=(uvv[a]+uvv[b])*0.5;if(normals){V3 z=nn[a]+nn[b];double l=len3(z);nn[a]=l?z*(1.0/l):z;}qs[a]+=qs[b];alive_v[b]=0;
    std::unordered_set<uint32_t> affected_edges;for(uint32_t fi:ids){Face before=old[std::distance(ids.begin(),std::find(ids.begin(),ids.end(),fi))];if(before.alive){affected_edges.insert(update_edge(before.v[0],before.v[1],-1));affected_edges.insert(update_edge(before.v[1],before.v[2],-1));affected_edges.insert(update_edge(before.v[2],before.v[0],-1));}Face&after=fs[fi];if(bad_face(after)){if(after.alive){after.alive=false;--count;for(int k=0;k<3;++k)vf[after.v[k]].erase(fi);}continue;}affected_edges.insert(update_edge(after.v[0],after.v[1],1));affected_edges.insert(update_edge(after.v[1],after.v[2],1));affected_edges.insert(update_edge(after.v[2],after.v[0],1));}
    /* Recompute every live edge incident on the changed 1-ring. */
    std::unordered_set<uint32_t> local=affected_edges;for(uint32_t fi:vf[a])if(fs[fi].alive){const Face&f=fs[fi];local.insert(emap[ekey(f.v[0],f.v[1])]);local.insert(emap[ekey(f.v[1],f.v[2])]);local.insert(emap[ekey(f.v[2],f.v[0])]);}for(uint32_t id:local){if(id>=es.size())continue;++es[id].version;recost(id);blocked.erase(ekey(es[id].a,es[id].b));}
  }
  uint32_t outn=0;std::vector<int64_t> remap(vcount,-1);for(uint32_t fi=0;fi<fs.size();++fi)if(fs[fi].alive&&!bad_face(fs[fi]))for(int k=0;k<3;++k)remap[fs[fi].v[k]]=0;for(uint32_t i=0;i<vcount;++i)if(remap[i]>=0)remap[i]=outn++;
  uint32_t oi=0;for(const Face&f:fs)if(f.alive&&!bad_face(f)){for(int k=0;k<3;++k)out_idx[oi++]=static_cast<uint32_t>(remap[f.v[k]]);}*out_icount=oi;for(uint32_t i=0;i<vcount;++i)if(remap[i]>=0){uint32_t j=static_cast<uint32_t>(remap[i]);out_pos[3*j]=static_cast<float>(p[i].x);out_pos[3*j+1]=static_cast<float>(p[i].y);out_pos[3*j+2]=static_cast<float>(p[i].z);if(uv&&out_uv){out_uv[2*j]=static_cast<float>(uvv[i].x);out_uv[2*j+1]=static_cast<float>(uvv[i].y);}if(normals&&out_normals){out_normals[3*j]=static_cast<float>(nn[i].x);out_normals[3*j+1]=static_cast<float>(nn[i].y);out_normals[3*j+2]=static_cast<float>(nn[i].z);}}*out_error=static_cast<float>(last);return 0;
 } catch(const std::exception&e){g_error=e.what();return 100;} catch(...){g_error="native exception";return 101;}
}
