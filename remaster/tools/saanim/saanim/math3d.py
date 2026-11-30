"""Numerical quaternion utilities. Layout references: https://gtamods.com/wiki/IFP; https://gtamods.com/wiki/Frame_List_(RW_Section)."""
import numpy as np

def qnorm(q):
    q=np.asarray(q,dtype=np.float64); n=np.linalg.norm(q)
    return q/n if n>1e-15 else np.array([0.,0.,0.,1.])
def qmul(a,b):
    x,y,z,w=a; X,Y,Z,W=b
    return np.array([w*X+x*W+y*Z-z*Y,w*Y-x*Z+y*W+z*X,w*Z+x*Y-y*X+z*W,w*W-x*X-y*Y-z*Z])
def qinv(q):
    q=np.asarray(q); return np.array([-q[0],-q[1],-q[2],q[3]])/(np.dot(q,q)+1e-30)
def qrotate(q,v):
    p=np.r_[v,0.]; return qmul(qmul(q,p),qinv(q))[:3]
def qmat(q):
    x,y,z,w=qnorm(q); return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
def matq(m):
    m=np.asarray(m); t=np.trace(m)
    if t>0:
        s=np.sqrt(t+1)*2; w=.25*s; x=(m[2,1]-m[1,2])/s; y=(m[0,2]-m[2,0])/s; z=(m[1,0]-m[0,1])/s
    else:
        i=int(np.argmax(np.diag(m))); j=(i+1)%3; k=(i+2)%3; s=np.sqrt(max(1e-30,1+m[i,i]-m[j,j]-m[k,k]))*2
        a=[0.,0.,0.,0.]; a[i]=.25*s; a[3]=(m[k,j]-m[j,k])/s; a[j]=(m[j,i]+m[i,j])/s; a[k]=(m[k,i]+m[i,k])/s; x,y,z,w=a
    return qnorm([x,y,z,w])
def euler_quat(axis,deg):
    r=np.deg2rad(deg)/2; a=np.zeros(3); a['XYZ'.index(axis.upper())]=np.sin(r); return qnorm([a[0],a[1],a[2],np.cos(r)])
def quat_angle(a,b):
    return 2*np.arccos(np.clip(abs(np.dot(qnorm(a),qnorm(b))),-1,1))
