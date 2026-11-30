"""Deterministic Garland--Heckbert QEM edge-collapse simplification.

The default is a real edge-collapse QEM at every mesh size.  ``fast=True`` is the
only face-decimation mode.  Initial planes, vertex quadrics, edge minimizers and
costs are NumPy-batched; mutable topology is flat face/index arrays with CSR
vertex-to-face seeds and per-vertex overflow lists.
"""
from __future__ import annotations
import heapq
import numpy as np


def _plane_batch(v, tri):
    n=np.cross(v[tri[:,1]]-v[tri[:,0]], v[tri[:,2]]-v[tri[:,0]])
    lens=np.linalg.norm(n,axis=1)
    out=np.zeros((len(tri),4),dtype=np.float64)
    good=lens>1e-15
    out[good,:3]=n[good]/lens[good,None]
    out[good,3]=-np.einsum('ij,ij->i',out[good,:3],v[tri[good,0]])
    return out

def _seams(v,uv,norm):
    if uv is None and norm is None:return set()
    groups={}; attrs={}
    for i,p in enumerate(v):
        pos=tuple(np.round(p,7)); a=[]
        if uv is not None:a.extend(np.round(np.asarray(uv[i]).ravel(),6).tolist())
        if norm is not None:a.extend(np.round(np.asarray(norm[i]).ravel(),5).tolist())
        key=tuple(a); groups.setdefault(pos,[]).append(i); attrs.setdefault(pos,set()).add(key)
    return {i for pos,ids in groups.items() if len(attrs[pos])>1 for i in ids}

def _fast_decimate(v,tri,target,uv,no):
    if target<=0: chosen=np.empty(0,np.int64)
    else: chosen=np.minimum((np.arange(target)*(len(tri)/float(target))).astype(np.int64),len(tri)-1)
    ot=tri[chosen] if len(chosen) else np.empty((0,3),np.int64)
    keep=np.unique(ot) if len(ot) else np.empty(0,np.int64)
    remap=-np.ones(len(v),np.int64); remap[keep]=np.arange(len(keep))
    out=(v[keep].astype(np.float32),remap[ot].astype(np.uint32))
    if uv is not None:out+=(np.asarray(uv)[keep].astype(np.float32),)
    if no is not None:out+=(np.asarray(no)[keep].astype(np.float32),)
    return out

def _edge_minima(q, e0, e1, pos):
    """Batched QEM minimizers; singular quadrics use the cheaper endpoint/midpoint."""
    Q=q[e0]+q[e1]; A=Q[:,:3,:3]; rhs=-Q[:,:3,3]
    scale=np.maximum(np.max(np.abs(A),axis=(1,2)),1.0)
    det=np.linalg.det(A); good=np.abs(det)>1e-12*scale**3
    p=(pos[e0]+pos[e1])*0.5
    if np.any(good):
        try:
            sol=np.linalg.solve(A[good],rhs[good][...,None])[...,0]; finite=np.all(np.isfinite(sol),axis=1)
            gi=np.flatnonzero(good); p[gi[finite]]=sol[finite]
        except np.linalg.LinAlgError:
            pass
    hp=np.concatenate([p,np.ones((len(p),1))],axis=1)
    cost=np.einsum('ni,nij,nj->n',hp,Q,hp)
    return cost,p

def _edge_minimum_scalar(q, a, b, pos):
    Q=q[a]+q[b]; A=Q[:3,:3]; r=-Q[:3,3]
    aa,bb,cc=A[0]; dd,ee=A[1,1],A[1,2]; ff=A[2,2]
    adj=np.array([[dd*ff-ee*ee,cc*ee-bb*ff,bb*ee-cc*dd],
                  [cc*ee-bb*ff,aa*ff-cc*cc,bb*cc-aa*ee],
                  [bb*ee-cc*dd,bb*cc-aa*ee,aa*dd-bb*bb]])
    det=aa*(dd*ff-ee*ee)-bb*(bb*ff-cc*ee)+cc*(bb*ee-cc*dd)
    scale=max(float(np.max(np.abs(A))),1.0)
    p=(pos[a]+pos[b])*0.5
    if abs(det)>1e-12*scale**3:
        z=adj@r/det
        if np.all(np.isfinite(z)):p=z
    hp=np.r_[p,1.]; return float(hp@Q@hp),p

def _simplify_mesh_python(vertices, indices, target_triangles=None, target_error=None, uv=None, normals=None,
                  preserve_boundary=True, return_error=False, fast=False):
    """Simplify using deterministic true QEM edge collapses.

    ``target_error`` is a maximum next-collapse quadric cost.  ``fast=True`` is
    the explicit, lower-quality face sampler and is never selected implicitly.
    """
    v=np.asarray(vertices,dtype=np.float64).copy(); tri=np.asarray(indices,dtype=np.int64).reshape(-1,3).copy()
    if len(tri) and (tri.min()<0 or tri.max()>=len(v)): raise ValueError('triangle index out of range')
    n0=len(tri); target=n0 if target_triangles is None else max(0,int(target_triangles))
    uv0=None if uv is None else np.asarray(uv,dtype=np.float64).copy()
    no=None if normals is None else np.asarray(normals,dtype=np.float64).copy()
    if target>=n0 or len(v)==0:
        out=(v.astype(np.float32),tri.astype(np.uint32))
        if uv is not None:out+=(uv0.astype(np.float32),)
        if normals is not None:out+=(no.astype(np.float32),)
        return out+(0.0,) if return_error else out
    if fast:
        out=_fast_decimate(v,tri,target,uv0,no); return out+(0.0,) if return_error else out

    # Remove degenerate input faces without creating Python objects per face.
    alive_t=np.ones(n0,dtype=bool); alive_t[np.any((tri==tri[:,[1,2,0]]),axis=1)]=False
    valid_initial=alive_t.copy(); count=int(alive_t.sum())
    if count<=target:
        keep_faces=np.flatnonzero(alive_t); keep=np.unique(tri[keep_faces]) if len(keep_faces) else np.empty(0,np.int64)
        remap=-np.ones(len(v),np.int64);remap[keep]=np.arange(len(keep));out=(v[keep].astype(np.float32),remap[tri[keep_faces]].astype(np.uint32))
        if uv is not None:out+=(uv0[keep].astype(np.float32),)
        if normals is not None:out+=(no[keep].astype(np.float32),)
        return out+(0.0,) if return_error else out

    # Vectorized initial Garland quadrics.
    planes=_plane_batch(v,tri[alive_t]); q=np.zeros((len(v),4,4),dtype=np.float64)
    qp=np.einsum('ni,nj->nij',planes,planes); fids=np.flatnonzero(alive_t)
    for k in range(3): np.add.at(q,tri[fids,k],qp)

    # CSR vertex -> face adjacency. Overflow only receives faces acquired after a
    # collapse; stale CSR entries are filtered by current tri membership.
    incid_v=np.repeat(np.arange(3,dtype=np.int64),len(fids))
    incid_f=np.tile(fids,3); incid_x=tri[fids].T.ravel()
    order=np.lexsort((incid_f,incid_x)); sx=incid_x[order]; sf=incid_f[order]
    counts=np.bincount(sx,minlength=len(v)); offsets=np.empty(len(v)+1,np.int64); offsets[0]=0;np.cumsum(counts,out=offsets[1:]); csr=sf
    overflow=[[] for _ in v]  # small per-vertex growth lists, not per-face objects
    alive_v=np.ones(len(v),bool)

    # Unique initial edges and incidence counts. A dictionary maps stable flat edge
    # ids; no edge/face Python objects are created.
    ee=np.concatenate((tri[fids][:,[0,1]],tri[fids][:,[1,2]],tri[fids][:,[2,0]]))
    ee=np.sort(ee,axis=1); edges=np.unique(ee,axis=0)
    edge_lookup={(int(a),int(b)):i for i,(a,b) in enumerate(edges)}
    ecount=np.zeros(len(edges),np.int32)
    for x,y in ee: ecount[edge_lookup[(int(x),int(y))]]+=1
    ever=np.zeros(len(edges),np.int64); epos=np.zeros((len(edges),3),np.float64); ecost=np.full(len(edges),np.inf)
    e0,e1=edges[:,0],edges[:,1]; ecost[:],epos[:]=_edge_minima(q,e0,e1,v)
    seam=_seams(v,uv0,no)
    boundary=np.zeros(len(v),bool)
    boundary[np.unique(edges[ecount==1])] = True
    # Keep boundary vertices fixed: this is conservative and preserves the
    # open-surface silhouette and the existing quality contract.
    locked=boundary if preserve_boundary else np.zeros(len(v),bool)

    # Flat face adjacency helpers.
    def ring(x):
        base=csr[offsets[x]:offsets[x+1]]
        extra=np.asarray(overflow[x],dtype=np.int64)
        ids=np.concatenate((base,extra)) if len(extra) else base
        if not len(ids): return ids
        ids=np.unique(ids); ids=ids[alive_t[ids]]
        return ids[np.any(tri[ids]==x,axis=1)]
    def edge_id(a,b,create=True):
        if a>b:a,b=b,a
        k=(int(a),int(b)); eid=edge_lookup.get(k)
        if eid is None and create:
            eid=len(edges)+len(nonlocal_edges); edge_lookup[k]=eid
            nonlocal_edges.append((a,b))
            return eid
        return -1 if eid is None else eid
    # Python cannot resize captured ndarrays, so newly seen edges are accumulated
    # in a compact pending list then appended once per collapse.
    heap=[]; nonlocal_edges=[]; blocked=set()
    def ensure_pending():
        nonlocal edges,ecount,ever,epos,ecost
        if not nonlocal_edges:return
        add=np.asarray(nonlocal_edges,dtype=np.int64).reshape(-1,2); nonlocal_edges.clear()
        edges=np.vstack((edges,add)); n=len(add);ecount=np.concatenate((ecount,np.zeros(n,np.int32)));ever=np.concatenate((ever,np.zeros(n,np.int64)));epos=np.vstack((epos,np.zeros((n,3))));ecost=np.concatenate((ecost,np.full(n,np.inf)))
        c,p=_edge_minima(q,add[:,0],add[:,1],v);ecost[-n:]=c;epos[-n:]=p
    # Initial heap has exact batched edge costs.
    for eid,(c,ver) in enumerate(zip(ecost,ever)):
        if (int(edges[eid,0]),int(edges[eid,1])) not in blocked: heapq.heappush(heap,(float(c),int(ver),eid))

    def rebuild_edges():
        nonlocal edges,edge_lookup,ecount,ever,epos,ecost,heap
        ff=np.flatnonzero(alive_t)
        ex=np.concatenate((tri[ff][:,[0,1]],tri[ff][:,[1,2]],tri[ff][:,[2,0]])) if len(ff) else np.empty((0,2),np.int64)
        edges=np.unique(np.sort(ex,axis=1),axis=0) if len(ex) else np.empty((0,2),np.int64)
        edge_lookup={(int(a),int(b)):i for i,(a,b) in enumerate(edges)}
        ecount=np.zeros(len(edges),np.int32)
        for a,b in ex: ecount[edge_lookup[(int(min(a,b)),int(max(a,b)))]]+=1
        ever=np.zeros(len(edges),np.int64);epos=np.zeros((len(edges),3),np.float64);ecost=np.full(len(edges),np.inf)
        if len(edges): ecost[:],epos[:]=_edge_minima(q,edges[:,0],edges[:,1],v)
        heap=[(float(c),0,int(i)) for i,c in enumerate(ecost) if (int(edges[i,0]),int(edges[i,1])) not in blocked];heapq.heapify(heap)

    def touch_edge(eid):
        if eid>=len(ever):return
        ever[eid]+=1
        if ecount[eid]>0 and alive_v[edges[eid,0]] and alive_v[edges[eid,1]]:
            a,b=edges[eid]; c,p=_edge_minimum_scalar(q,int(a),int(b),v);ecost[eid]=c;epos[eid]=p;heapq.heappush(heap,(float(c),int(ever[eid]),eid))
    def update_face_edges(oldf,newf):
        olde=np.sort(np.vstack((oldf[:,[0,1]],oldf[:,[1,2]],oldf[:,[2,0]])),axis=1)
        newe=np.sort(np.vstack((newf[:,[0,1]],newf[:,[1,2]],newf[:,[2,0]])),axis=1)
        touched=[]
        for a,b in olde:
            eid=edge_lookup.get((int(a),int(b)),-1)
            if eid>=0: ecount[eid]-=1; touched.append(eid)
        new_ids=[edge_id(a,b) for a,b in newe]
        ensure_pending()
        for eid in new_ids:
            ecount[eid]+=1; touched.append(eid)
        return touched

    last=0.0
    def valid_position(oldf,newf,p,a,b):
        nondeg=np.logical_and.reduce((newf[:,0]!=newf[:,1],newf[:,1]!=newf[:,2],newf[:,0]!=newf[:,2]))
        if not np.any(nondeg): return True
        oldn=np.cross(v[oldf[nondeg,1]]-v[oldf[nondeg,0]],v[oldf[nondeg,2]]-v[oldf[nondeg,0]])
        ni=newf[nondeg]; pos=v[ni].copy(); pos[ni==a]=p
        newn=np.cross(pos[:,1]-pos[:,0],pos[:,2]-pos[:,0])
        if np.any(np.einsum('ij,ij->i',oldn,newn)<-1e-12): return False
        if no is not None:
            nn=no[ni].mean(axis=1); dots=np.einsum('ij,ij->i',newn,nn); ln=np.linalg.norm(nn,axis=1)
            if np.any((ln>0)&(dots<0)): return False
        return True

    while count>target:
        if not heap:
            rebuild_edges()
            if not len(heap): break
        cost,ver,eid=heapq.heappop(heap)
        if eid>=len(edges) or ver!=ever[eid] or ecount[eid]<=0:continue
        a,b=map(int,edges[eid])
        if not alive_v[a] or not alive_v[b] or a in seam or b in seam or locked[a] or locked[b]:
            blocked.add((a,b)); ever[eid]+=1;continue
        p=epos[eid]
        if target_error is not None and cost>float(target_error):break
        ids=np.unique(np.concatenate((ring(a),ring(b))))
        oldf=tri[ids]; newf=oldf.copy();newf[newf==b]=a
        nondeg=np.logical_and.reduce((newf[:,0]!=newf[:,1],newf[:,1]!=newf[:,2],newf[:,0]!=newf[:,2]))
        if not valid_position(oldf,newf,p,a,b):
            alternatives=(v[a].copy(),v[b].copy(),(v[a]+v[b])*0.5)
            p2=next((z for z in alternatives if valid_position(oldf,newf,z,a,b)),None)
            if p2 is None:
                blocked.add((a,b)); ever[eid]+=1; continue
            p=p2
        last=max(last,float(cost)); v[a]=p
        if uv0 is not None:uv0[a]=(uv0[a]+uv0[b])*0.5
        if no is not None:
            z=no[a]+no[b];ln=np.linalg.norm(z);no[a]=z/ln if ln else z
        # Update all affected faces and flat overflow incidence.
        dead=~nondeg; alive_t[ids[dead]]=False; count-=int(dead.sum()); tri[ids[nondeg]]=newf[nondeg]
        for fid,t in zip(ids[nondeg],newf[nondeg]):
            for x in t: overflow[int(x)].append(int(fid))
        touched=update_face_edges(oldf,newf[nondeg])
        alive_v[b]=False;q[a]+=q[b]
        # Quadric changed at a: recost every edge in its current 1-ring.
        local_faces=ring(a); local=[]
        for t in tri[local_faces]:
            for x,y in ((t[0],t[1]),(t[1],t[2]),(t[2],t[0])):
                z=edge_lookup.get((min(int(x),int(y)),max(int(x),int(y))))
                if z is not None:local.append(z)
        ensure_pending()
        for z in sorted(set(touched+local)):
            if ecount[z]>0: touch_edge(z)
        blocked.difference_update((tuple(map(int,edges[z])) for z in set(touched+local) if z<len(edges)))
    keep_faces=np.flatnonzero(alive_t); keep=np.unique(tri[keep_faces]) if len(keep_faces) else np.empty(0,np.int64)
    remap=-np.ones(len(v),np.int64);remap[keep]=np.arange(len(keep));out=(v[keep].astype(np.float32),remap[tri[keep_faces]].astype(np.uint32))
    if uv is not None:out+=(uv0[keep].astype(np.float32),)
    if normals is not None:out+=(no[keep].astype(np.float32),)
    return out+(float(last),) if return_error else out

def simplify_mesh(vertices, indices, target_triangles=None, target_error=None, uv=None,
                  normals=None, preserve_boundary=True, return_error=False, fast=False,
                  backend='auto'):
    """Simplify with the native backend when available, or the reference Python path.

    ``backend`` is ``'auto'`` (default), ``'native'``, or ``'python'``.  The
    native core intentionally receives the same seam, boundary, foldover and
    target rules as the reference implementation.
    """
    if backend not in ('auto', 'native', 'python'):
        raise ValueError("backend must be 'auto', 'native', or 'python'")
    if backend == 'auto':
        import os
        forced = os.environ.get('SAMESH_BACKEND', '').strip().lower()
        if forced in ('python', 'native'):
            backend = forced
    if backend == 'python' or fast:
        return _simplify_mesh_python(vertices, indices, target_triangles, target_error,
                                     uv, normals, preserve_boundary, return_error, fast)
    from . import native
    if not native.available():
        if backend == 'native':
            raise RuntimeError(native.reason())
        return _simplify_mesh_python(vertices, indices, target_triangles, target_error,
                                     uv, normals, preserve_boundary, return_error, fast)
    import numpy as np
    v = np.asarray(vertices)
    tri = np.asarray(indices)
    n0 = int(tri.size // 3) if tri.ndim != 0 else 0
    target = n0 if target_triangles is None else max(0, int(target_triangles))
    # The reference intentionally returns the original mesh before degenerate
    # filtering when target >= input; preserve that exact observable behavior.
    if target >= n0 or fast or len(v) == 0:
        return _simplify_mesh_python(vertices, indices, target_triangles, target_error,
                                     uv, normals, preserve_boundary, return_error, fast)
    result = native.simplify(v, tri, target, uv=uv, normals=normals,
                             preserve_boundary=preserve_boundary,
                             target_error=target_error)
    return result if return_error else result[:-1]

def simplify(vertices, indices, **kwargs):
    return simplify_mesh(vertices, indices, **kwargs)
