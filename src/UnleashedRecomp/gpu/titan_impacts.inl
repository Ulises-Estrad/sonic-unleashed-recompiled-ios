// Both fights use the same spinning common ring, launch arc and fade.
// A Vulcan round can emit a single ring without putting Sonic in stun.
static void drawLostRing(View &g,V pos,const M &orientation,const M &cameraPlane,
                         float perspective,int index,float u,bool solid=true)
{
    const V right=cameraPlane.r[0], up=cameraPlane.r[1], forward=-cameraPlane.r[2];
    float a=index*2.39996f, spread=(.26f+.037f*(index%5))*(1.48f*u-.48f*u*u);
    V off=(right*cosf(a)+up*sinf(a))*spread+up*(.31f*u-.53f*u*u)+forward*(.026f+.225f*u);
    float size=.036f*ease((1-u)*LaunchTicks/13.f)*ease(u*12);
    g.draw(g.ring,scale(size*perspective)*rot(.16f,a+u*10,0)*orientation*
           tr(pos+off*perspective),6,XMVectorSplatOne(),solid);
}

// The full scatter and magma crown share the native SSonic_damage clock.
static void drawDamageEffects(View &g, const Battle &b, const M &orientation, const M &cameraPlane,
                              float perspective, V origin=v(), float units=1.f, Mesh *crown=nullptr,
                              bool scatter=true)
{
    const V pos=origin+b.pos*units;
    const float t=b.t/60.f;
    if (b.dead >= 80)
    {
        // Use the native magma crown at surface contact. Fade it with the
        // stage and let the original death clip continue below the rim.
        V surface = origin+XMVectorSetY(b.launchTo,GaiaLavaY)*units;
        float age = float(b.dead-80);
        float spread = ease(age/11.f);
        float life = ease(age/4.f)*(1-ease((age-9)/14.f));
        const float size=crown ? units*2.45f : 1.f;
        g.draw(crown ? *crown : g.splash,scale((.28f+1.78f*spread)*size/159.f)*rot(0,t,0)*tr(surface),7,
               XMVectorSet(1,.74f,.29f,life));
        // Dragoon's lava writes depth. Keep the entire glow above the surface.
        const M glow=crown ? rot(XM_PIDIV2,0,0)*tr(surface+v(0,.045f*units,0)) : cameraPlane*tr(surface);
        g.draw(g.halo,scale((.57f+2.35f*spread)*size)*glow,7,
               XMVectorSet(1,.42f,.015f,life*.89f));
    }
    if (scatter && b.stun && !b.repelled)
    {
        const float u=(LaunchTicks-b.stun)/float(LaunchTicks);
        for (int i=0;i<13;++i)
            drawLostRing(g,pos,orientation,cameraPlane,perspective,i,u);
    }
}

// Use the same 13 common rings for both fights. Stun counts down
// through a fatal fall too. A harmless push never costs rings.
static void drawDamageRings(View &g, const Battle &b, V right, V up, V forward,
                            const M &orientation, float perspective)
{
    if (!b.stun || b.repelled)
        return;
    float u = (LaunchTicks - b.stun) / float(LaunchTicks);
    const M plane(right, up, -forward, XMVectorSet(0,0,0,1));
    for (int i = 0; i < 13; i++)
        drawLostRing(g,b.pos,orientation,plane,perspective,i,u,false);
}

// D21 / P22 / S08 / C5 / T01. Depth-tested in the same camera as both actors.
// Each line has a stable world-space centreline. Only its narrow edge faces the lens.
static void drawImpacts(View &g, const Battle &b, V cam,V forward,const M &plane,
                        float perspective,const M &orientation)
{
    if(b.dead || g.spark.empty())return;
    if(g.streaks.empty()){g.streaks.emplace_back();g.streaks[0].tex="white";}
    auto &part=g.streaks.front();
    auto &vb=part.vb;auto &ib=part.ib;
    vb.clear();ib.clear();
    const V hot=v(1,.87f,.36f),sun=v(1,.46f,.036f),white=v(1,1,1),
            flame=v(1,.23f,.018f),violet=v(.54f,.17f,1),ice=v(.96f,.68f,1);
    auto seed=[](unsigned n){
        n=(n^61u)^(n>>16);n*=9u;n^=n>>4;n*=0x27d4eb2du;n^=n>>15;
        return (n>>8)*(1.f/16777216.f);
    };
    auto facing=[&](V p){return dot3(p-cam,forward);};
    auto glow=[&](V p,float span,V color,float a,bool spike=false,float turn=0.f){
        if(a<.015f || span<.0001f || facing(p)<.016f)return;
        g.draw(spike?g.spark:g.halo,scale(span)*rot(0,0,turn)*plane*tr(p),7,XMVectorSetW(color,sat(a)));
    };
    auto strip=[&](V p,V q,V r,V s,V col,float a,float end,float edge=1.f){
        if(max(a,end)<.004f || vb.size()>65530)return;
        unsigned k=unsigned(vb.size());
        auto push=[&](V pt,float alpha,float side){
            Vertex item{};
            XMStoreFloat3(&item.p,pt);XMStoreFloat3(&item.n,col);
            item.uv={sat(alpha),side};vb.push_back(item);
        };
        push(p,a,-edge);push(q,end,edge);push(r,a,-edge);push(s,end,edge);
        for(unsigned j:{0,1,2,2,1,3})ib.push_back(static_cast<unsigned short>(k+j));
    };
    auto stroke=[&](V p,V q,float width,V col,float a,float tail=1.f){
        if(a<.006f || width<.00001f || facing(p)<.011f || facing(q)<.011f)return;
        V x=XMVector3Cross(q-p,forward);
        float mag=length3(x);
        if(mag<.000001f)return;
        V u=x*(.5f*width/mag),w=u*tail;
        strip(p-u,p+u,q-w,q+w,col,a,a);
    };
    auto arc=[&](V at,V x,V y,float radius,float width,V color,float a,float angle=0.f,float part=1.f){
        auto point=[&](float t){return at+(x*cosf(t)+y*sinf(t))*radius;};
        V prev=point(angle);
        for(int i=1;i<=48;++i){
            V next=point(angle+XM_2PI*part*i/48.f);
            stroke(prev,next,width,color,a);
            prev=next;
        }
    };

    // P22. The four lanes travel from behind the shoulders, with three narrow
    // red-orange fins each. The airborne path joins the manually aimed ray.
    for(const auto &h:b.hits)
    {
        if(h.age<0)continue;
        float exit=h.landed ? float(h.age-h.connectedAt) : float(h.age-h.impact);
        const float travelTick=sat(float(h.age)/h.impact);
        float alpha=h.kick?1.f:ease((travelTick*9.f+1.f)/3.f)*(1-ease(exit*11.f/(16.f*4.f)));
        if(alpha<.005f)continue;
        int k=h.jab,side=h.side;
        V x=h.across,y=unit(XMVector3Cross(x,h.dir)),z=-h.dir;
        float actor=.074f*perspective;
        auto sizeAt=[&](float depth){return actor+max(0.f,depth)*.29f;};
        float t=travelTick;
        float depth=h.reach()*h.progress(h.age);
        float size=sizeAt(depth);
        if(!h.kick){
            auto path=[&](float u){
                u=sat(u);
                float dist=h.reach()*h.progress(u*h.impact);
                float spread=sinf(u*XM_PI);
                float lateral=side*(k%2?-1.f:1.f)*(.18f+.34f*spread);
                float height=-.36f+.63f*u+(k==0||k==3?1:-1)*(.16f+.093f*spread);
                float follow=1-ease((u-.49f)/.51f);
                return h.start+h.dir*dist+(x*lateral+y*height+z*(.61f-2.39f*u))*(actor*follow);
            };
            V p=path(t);
            if(facing(p)<.025f)continue;
            float diam=(.154f+.14f*ease(t))*(1-.32f*ease(exit/4.f))*size;
            M hand=XMMatrixScaling(float(side),1,1) *
                XMMatrixRotationX(XMConvertToRadians(-5.f+4*cosf(t*3))) *
                XMMatrixRotationY(XMConvertToRadians(side*(53-31*ease(t)))) *
                XMMatrixRotationZ(XMConvertToRadians(side*(-12.f+k*6))) *
                M(x,y,z,XMVectorSet(0,0,0,1));
            g.echo(false,scale(diam)*hand*tr(p),alpha);
            glow(p,diam*2.1f,flame,.39f*alpha);
            float spin=t*XM_2PI*side+k;
            for(int j=0;j<3;++j){
                // Share both edges around bends. Use the local size here, not
                // the fist's final impact width beside the lens.
                constexpr int sections=24;
                V samples[sections+1], offsets[sections+1];
                float width[sections+1], intensity[sections+1];
                for(int i=0;i<=sections;i++){
                    float u=float(i)/sections,angle=spin*.38f+XM_2PI*j/3+.45f*u;
                    float phase=t-min(t,.58f)*u;
                    float local=sizeAt(h.reach()*h.progress(phase*h.impact));
                    float radius=(.16f+.43f*u)*diam*(1-.67f*u)*local/size;
                    V q=path(phase)+(x*cosf(angle)+y*sinf(angle))*radius;
                    samples[i]=q;
                    width[i]=.014f*local*sinf(u*XM_PI);
                    intensity[i]=alpha*ease((facing(q)-.024f)/.12f)*(1-ease((u-.7f)/.3f));
                }
                V normal=x;
                for(int i=0;i<=sections;i++){
                    V tangent=samples[min(sections,i+1)]-samples[max(0,i-1)];
                    V sideVec=XMVector3Cross(tangent,samples[i]-cam);
                    if(length3(sideVec)>.000001f)
                        normal=unit(sideVec)*(dot3(sideVec,normal)<0 ? -1.f : 1.f);
                    offsets[i]=normal*width[i];
                }
                for(int i=1;i<=sections;i++){
                    V a=samples[i-1],c=samples[i];
                    float opacity=.5f*(intensity[i-1]+intensity[i]);
                    if(opacity<.006f)continue;
                    auto band=[&](float scale,V color,float gain){
                        V j0=offsets[i-1]*scale, j1=offsets[i]*scale;
                        strip(a-j0,a+j0,c-j1,c+j1,color,opacity*gain,opacity*gain);
                    };
                    band(2.6f,flame,.23f);
                    band(1.f,flame,.89f);
                    band(.28f,hot,.82f);
                }
            }
        }else{
            // S08 Sundial. A spinning half-ring with a hot leading edge, an
            // amber sheet behind it and sixteen spokes. No oversized shoe.
            const float age = 14*t + max(0.f,exit)*29.f/Rig::SpinFrames;
            float tilt=XMConvertToRadians(60-(1-t)*119+1.8f*(age-14));
            float fade=ease(age/5.f)*(1-ease((age-14.f)/7.f));
            V w=x*cosf(tilt)+y*sinf(tilt),u=y*cosf(tilt)-x*sinf(tilt);
            V center=h.point(h.age)+z*(actor*(.57f-.16f*min(6.f,age))*(1-sat((age-6.f)/8.f)));
            float r=(.37f+.63f*ease(age/11.f))*size;
            V shade=v(1,.60f,.036f);
            auto edge=[&](float f,float offset){
                float k=f*2-1,d=offset*sinf(f*XM_PI);
                return center+(w*((1.005f-.228f*powf(fabsf(sinf(tilt)),3))*sinf(k*1.65f))+
                    u*(.48f*(cosf(k*1.77f)-.9f)-.64f*d)+z*(.35f*k*k+d))*r;
            };
            for(int j=0;j<68;++j){
                float t0=j/68.f,t1=(j+1)/68.f;
                V a=edge(t0,0),c=edge(t1,0),p=edge(t0,.15f),q=edge(t1,.15f);
                float width=sinf(XM_PI*(t0+t1)*.5f)*r;
                strip(a,p,c,q,shade,.78f*fade,.21f*fade,0);
                strip(p,edge(t0,.3f),q,edge(t1,.3f),shade,.24f*fade,0,0);
                stroke(a,c,.067f*width,shade,.39f*fade);
                stroke(a,c,.026f*width,hot,fade);
                stroke(a,c,.009f*width,white,fade);
                stroke(p,q,.009f*width,shade,.81f*fade);
            }
            for(int j=0;j<16;++j){
                float f=(j+.45f)/16;
                stroke(edge(f,0),edge(f,j%2?.64f:.34f),.013f*r,hot,fade,.13f);
            }
        }
    }

    // D21 Violet Pulse. Use the side chosen for this claw and the two
    // animated knuckles. A missed parry has no impact event and no flash.
    if(b.parried>8 && b.swat && !b.special)
    {
        int side=b.swatSide;
        int j=g.sonic.id.at(side>0?"Hand_R":"Hand_L");
        float r=.193f*perspective;
        V x=orientation.r[0]*float(side),y=orientation.r[1],z=orientation.r[2];
        V hand=mix(g.sonic.world[j+6].r[3],g.sonic.world[j+9].r[3],.52f);
        V p=XMVectorSetW(hand,0)-z*(.047f*r);
        float u=(24-b.parried+.38f)/16.f,burst=1-powf(1-u,3);
        float alpha=1-ease(u),pulse=1-ease(2.5f*u);
        V a=unit(x*.92f-y*.12f+z*.36f),h=unit(x*.16f+y*.98f-z*.085f);
        V n=unit(x*.36f-y*.12f-z*.93f);
        glow(p,r*(.24f+.22f*burst),violet,alpha*.8f);
        glow(p,r*(.12f+.08f*burst),ice,pulse);
        glow(p,r*(.18f+.13f*burst),white,.93f*pulse,true,side*(.2f+u*.42f));
        for(int i=0;i<3;++i){
            float t=sat(u*1.16f-i*.113f);
            if(t<=0)continue;
            float rad=r*(.035f+(.329f-i*.023f)*(1-powf(1-t,3)));
            V center=p+(a*(.04f*burst)-n*(i*.032f))*r;
            float angle=.4f+burst+i*.8f,fade=(1-ease(t))*(i?.77f:1.f);
            arc(center,a,h,rad,r*.044f,violet,.46f*fade,angle,i?.65f:1);
            arc(center,a,h,rad,r*(i?.009f:.015f),i?ice:violet,fade,angle,i?.65f:1);
            if(i==1)arc(center,a,h,rad,r*.005f,ice,fade,angle+4.4f,.21f);
        }
        for(int i=0;i<29;++i){
            float theta=i<9?XM_2PI*i/9.f+.28f*u:i*2.4f;
            float len=r*(i<9?.28f:.11f+.34f*seed(17*i));
            V d=(a*cosf(theta)+h*sinf(theta)+n*(.35f*seed(i)))*len*burst;
            stroke(p+d*(i<9?.68f:.81f),p+d,r*.007f,ice,alpha,.3f);
        }
    }
    // C5 Embers. The leading spark stays on the actual eye surface as the
    // next projections arrive. Keep a separate seed for every hit.
    for(const auto& h:b.impacts)
    {
        int age=b.t-h.tick,span=h.kick?15:9;
        if(h.burst || age<0 || age>=span || facing(h.at)<.12f)continue;
        V x=h.right,z=-h.dir,y=unit(XMVector3Cross(z,x));
        float power=(h.kick?1.98f:.86f)*clamp(.245f*facing(h.at),.7f,5.f);
        float f=(age+.1f)/span,u=1-powf(1-f,3),alpha=1-ease(f),flash=1-ease(f*2.1f);
        V p=h.at+z*(power*.048f);
        glow(p,power*(.69f+f*.75f),flame,alpha*.86f);
        glow(p,power*.325f,white,flash);
        glow(p,power*.77f,hot,.75f*flash,true,age*.12f+h.jab);
        for(int i=0;i<23;++i){
            unsigned id=h.tick*37+i*17+h.jab*131;
            float theta=2.39996f*i+seed(id);
            V d=(x*cosf(theta)+y*sinf(theta)+z*(.12f+.68f*seed(id+1)))*
                ((.065f+.33f*u)*power*(.61f+.91f*seed(id+7)));
            V point=p+d-y*(u*u*.083f*power);
            float a=alpha*(.53f+.47f*seed(id+29));
            stroke(point,point-d*(.32f-.21f*u),.013f*power,flame,a,.26f);
            glow(point,.061f*power,hot,a);
        }
    }

    // T01 Solar Sunburst. The charge, trailing strands, turns and four
    // contacts are driven by the same Hermite path and timer as gameplay.
    if(b.special){
        int t=b.special;
        float wind=ease((t-1)/17.f)*ease((145-t)/16.f);
        float speed=ease((t-17)/7.f)*ease((140-t)/10.f);
        float s=wind*(.9f+.37f*speed);
        V x=plane.r[0],y=plane.r[1],z=plane.r[2];
        V pos=b.pos;
        float local=s*min(1.f,max(.055f,.09f*facing(pos)));
        glow(pos,4.8f*local,sun,.6f*wind);
        glow(pos,2.3f*local,hot,.28f*wind);
        if(t<=21){
            float a=ease((t-2)/7.f)*ease((22-t)/8.f);
            float scale=min(.62f,.074f*perspective*(1+17*b.burstPull()));
            for(int j=0;j<12;++j){
                float q=(j+seed(j+7))*.524f;
                V d=(x*cosf(q)+y*sinf(q)+z*(.66f*seed(j+5)-.3f))*scale;
                float len=.65f+(4.5f+seed(j)*2)*(1-ease((t+seed(12+j)*4)/20.f));
                stroke(pos+d*len,pos+d*(len+.84f),.043f*scale,sun,a,.12f);
            }
            arc(pos,x,y,(.28f+3.22f*(1-ease(t/20.f)))*scale,.04f*scale,hot,a*.63f,.11f*t,.81f);
        }
        if(speed>.001f){
            V prev=pos,trail[3]={pos,pos,pos};
            for(int i=1;i<=24;++i){
                float u=i/24.f,r=powf(1-u,1.14f)*s;
                V q=b.passPosition(t-.5f*i);
                stroke(prev,q,.71f*r,sun,.16f*speed);
                stroke(prev,q,.39f*r,sun,.49f*speed);
                stroke(prev,q,.21f*r,hot,.84f*speed);
                stroke(prev,q,.08f*r,white,speed);
                for(int j=0;j<3;++j){
                    float angle=XM_2PI*u+j*2.094f+.19f*t;
                    float radius=(.16f+.59f*sinf(u*2.86f))*s;
                    V p=q+(b.burstRight*cosf(angle)+unit(XMVector3Cross(b.burstDir,b.burstRight))*sinf(angle))*radius;
                    stroke(trail[j],p,.034f*r,j?hot:white,speed*.78f);
                    trail[j]=p;
                }
                prev=q;
            }
        }
        for(int j=0;j<4;++j){
            int age=t-32-j*28,span=j==3?25:17;
            if(age<0||age>=span)continue;
            V p=b.passPosition(float(32+j*28))+b.burstDir*1.68f;
            float power=j==3?1.49f:1+j*.069f,u=(age+.25f)/span;
            float fade=1-ease(u),pulse=1-ease(u*3.3f);
            float r=(1.02f+4.62f*(1-powf(1-u,3)))*power;
            constexpr float tilt[]={-.63f,.57f,-.81f,.78f};
            float phi=tilt[j];
            V ax=unit(mix(b.burstRight,x,.55f)),ay=unit(mix(unit(XMVector3Cross(b.burstDir,b.burstRight)),y,.68f));
            auto radial=[&](float angle){return ax*cosf(angle)+ay*sinf(angle);};
            glow(p,11*power,sun,fade*.94f);
            glow(p,6*power,hot,pulse);
            glow(p,3.2f*power,white,pulse);
            glow(p,7.7f*power,white,pulse,true,phi);
            arc(p,ax,ay,.87f*r,.091f*power,sun,fade,phi+u,.84f);
            arc(p,ax,ay,1.02f*r,.031f*power,hot,.91f*fade,phi-1.8f-u,.56f);
            if(j==3){
                arc(p,ax,ay,1.31f*r,.07f*power,hot,.82f*fade,-1.6f-u,.91f);
                arc(p,ax,ay,1.17f*r,.027f*power,sun,.87f*fade,1.75f+u,.64f);
            }
            for(int k=0;k<9;++k){
                V d=radial(XM_2PI*k/9+phi+u*.17f)*r;
                stroke(p+d*.17f,p+d*(.84f+.76f*seed(71*j+k)),.108f*power*fade,sun,fade,.08f);
            }
            for(int sign:{-1,1}){
                if(j!=3 && sign<0)continue;
                for(int side:{-1,1}){
                    V tip=p+radial(phi*sign)*(r*1.47f*side);
                    stroke(p,tip,.42f*power,hot,fade*.28f,.04f);
                    stroke(p,tip,.15f*power,hot,fade,.06f);
                    stroke(p,tip,.067f*power,white,fade,.08f);
                }
            }
            for(int k=0;k<(j==3?52:31);++k){
                V d=radial((k+seed(k+24))*2.4f+phi)*(r*(.58f+1.03f*seed(k+71*j)));
                V tip=p+d+z*(r*.34f*seed(k*7))-ay*(u*u*power*1.2f);
                stroke(tip,tip-d*(.23f-.17f*u),power*(.018f+.046f*seed(k+72)),hot,fade,.2f);
                if(k%3==0)glow(tip,.33f*power,white,fade);
            }
        }
    }
    if(!ib.empty()){
        part.size=int(ib.size());part.last=g.serial-1;
        g.draw(g.streaks,XMMatrixIdentity(),17);
    }
}

