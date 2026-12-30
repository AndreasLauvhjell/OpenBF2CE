"""How much of the sun reaches flat ground through a round cloud of smoke? Follows light by light through the cloud (Henyey-Greenstein) and counts what arrives, straight or scattered.
python -I test-smoke-light.py : for three kinds of smoke and four thicknesses, in the middle of the shadow and 3, 5 and 8 m beside it. The last numbers are smokeShade 0.6, 1 and 2 of the shader
(throughSmoke in openbf2_bounce.fx, OBF2_SMOKE_SHADE and OBF2_SMOKE_THROUGH in OpenBF2_Strength.fxh)."""
import numpy as np
rng=np.random.default_rng(3)
def run(tau,alb,g,R=5.,h=4.,elev=48,n=1500000):
    e=np.radians(elev); d0=np.array([np.cos(e),0,-np.sin(e)])
    # density paraboloid: k(r)=k0(1-r2/R2), through the middle = k0*4R/3 = tau
    k0=tau*3/(4*R); half=16.
    # start on plane z=20, aimed so that the ground square [-half,half]^2 around shadow is covered
    sh=h/np.tan(e)     # shadow middle at x = sh when cloud at x=0
    gx=rng.uniform(-half,half,n)+sh; gy=rng.uniform(-half,half,n)
    p=np.stack([gx,gy,np.zeros(n)],1)-d0*(h+R+1)/np.sin(e)
    d=np.repeat(d0[None],n,0); w=np.ones(n); ids=np.arange(n)
    hits=[];first=np.ones(n,bool)
    for it in range(4000):
        s=-np.log(rng.uniform(size=len(p)))/k0
        q=p+d*s[:,None]
        down=q[:,2]<=0
        # ground reached before the event
        if down.any():
            t=p[down,2]/-d[down,2]; hit=p[down]+d[down]*t[:,None]; hits.append(np.column_stack([hit[:,0]-sh,hit[:,1],w[down]]))
        out=(q[:,2]>h+R+0.5)&(d[:,2]>0)|(np.abs(q[:,0])>60)|(np.abs(q[:,1])>60)
        keep=~down&~out
        p,d,w=q[keep],d[keep],w[keep]
        if not len(p): break
        r2=((p-[0,0,h])**2).sum(1)/R/R
        real=rng.uniform(size=len(p))<np.maximum(1-r2,0)
        w=np.where(real,w*alb,w); m=real.sum()
        if m:
            u=rng.uniform(size=m); c=(1+g*g-((1-g*g)/(1-g+2*g*u))**2)/(2*g) if g else 2*u-1
            ph=rng.uniform(0,2*np.pi,m); si=np.sqrt(1-c*c); v=d[real]
            a=np.where(np.abs(v[:,2:3])<.9,[[0,0,1.]],[[1.,0,0]]); t1=np.cross(a,v); t1/=np.linalg.norm(t1,axis=1)[:,None]; t2=np.cross(v,t1)
            d[real]=v*c[:,None]+t1*(si*np.cos(ph))[:,None]+t2*(si*np.sin(ph))[:,None]
        k=w>.02; p,d,w=p[k],d[k],w[k]
    H=np.concatenate(hits); dens=n/(2*half)**2
    f=lambda x,y,a=1.: H[(np.abs(H[:,0]-x)<a)&(np.abs(H[:,1]-y)<a),2].sum()/(4*a*a)/dens
    return [f(0,0),(f(0,3)+f(0,-3))/2,(f(0,5)+f(0,-5))/2,(f(0,8)+f(0,-8))/2]
if __name__=='__main__':
    for name,alb,g in(('white grenade',.99,.8),('grey (as drawn)',.93,.8),('oil / wreck',.45,.6)):
        for tau in(1.5,3,5,8): print(f'{name:16} tau {tau:3}: middle, 3 m, 5 m, 8 m to the side:',' '.join('%.2f'%v for v in run(tau,alb,g)),' direct only %.2f'%np.exp(-tau),' game 0.6: %.2f, 1: %.2f, 2: %.2f'%(1-.51*(1-np.exp(-tau)),1-.85*(1-np.exp(-tau)),1/(1+.5*tau)),flush=True)
