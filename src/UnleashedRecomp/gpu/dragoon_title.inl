// BossCommon's 04_Anim. Submit the sampled card after the actors in the
// native stage pass. Its coordinates use the original 1280 x 720 canvas.
struct Title
{
    struct Frame { float x,y,w,h,alpha; };
    struct Layer
    {
        Mesh shape;
        vector<Frame> frames;
        bool additive=false;
    };
    Layer layers[10];

    void read(View &g,File &file)
    {
        static_assert(sizeof(Frame)==20);
        for (auto &part:layers)
        {
            const int texture=file.n();
            part.additive=file.n()!=0;
            if (texture>1) throw runtime_error("Invalid title atlas");
            auto uv=file.many<float>(4);
            g.bill(part.shape,texture ? "ed/mat_boss_en_001" : "ed/mat_result_comon_001");
            for (auto &vertex:part.shape.front().vb)
            {
                vertex.uv.x=vertex.uv.x ? uv[2] : uv[0];
                vertex.uv.y=vertex.uv.y ? uv[3] : uv[1];
            }
            part.frames=file.many<Frame>(Fight::StartMotion+1);
        }
    }

    void draw(View &g,int tick,bool reverseDepth)
    {
        if (tick<0 || tick>Fight::StartMotion) return;
        const M saved=g.f.vp;
        g.f.vp=XMMatrixIdentity();
        const float sx=min(1.f,(16.f/9.f)/g.aspect);
        const float sy=min(1.f,g.aspect/(16.f/9.f));
        for (auto &part:layers)
        {
            const auto &sample=part.frames[tick];
            if (sample.alpha<=0 || sample.h<=0) continue;
            const M quad=XMMatrixScaling(sample.w*sx,sample.h*sy,1)*
                tr(v((2*sample.x-1)*sx,(1-2*sample.y)*sy,reverseDepth ? .999f : .001f));
            g.draw(part.shape,quad,part.additive ? 7 : 27,rgba(1,1,1,sample.alpha));
        }
        g.f.vp=saved;
    }
};
