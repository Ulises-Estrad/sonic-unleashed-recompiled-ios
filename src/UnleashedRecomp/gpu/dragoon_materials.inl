// Use the same stage program, blend state and uniforms on the live
// scene attachments and when rendering directly into a capture target.
enum class StagePass { Solid, Alpha, Additive, Surface, Translucent, Crosswind, Energy };
static StagePass stageProgram(int mode,bool opaque)
{
    if (mode==27) return StagePass::Alpha;
    if (mode==28 || mode==29 || mode==34 || mode==35 || mode==36 || mode==37) return StagePass::Energy;
    if (mode==26 || mode==30 || mode==32 || mode==33) return StagePass::Translucent;
    if (mode>=22) return StagePass::Surface;
    if (opaque) return StagePass::Solid;
    return mode==7 || mode==16 || mode==17 ? StagePass::Additive : StagePass::Alpha;
}
void setMaterial(int mode,const Part &part)
{
    if (mode==22 || mode==23 || mode==25 || mode==34)
        f.shotCurve=dragoonMaps(mode,part.tex,part.lit);
    const bool timed=mode==8 || mode==16 || mode==24 || mode==28 || mode==29 || mode==36;
    f.param=XMVectorSet(float(mode==27 ? 7 : mode),float(part.lit),
                        timed ? shotTime : mode>=9 ? jaw : flash,float(images.at(part.tex)));
}

// Four per-draw slots in Titan's existing constant buffer. A missing
// optional normal map must never index texture 0 in the guest table.
V dragoonMaps(int mode,const S &key,int material) const
{
    if (mode==25)
        return v(float(images.at("ed/egbboss_stone_sk_criff01_nrm")),
                 float(images.at("ed/egbboss_stone_sk_criff01_pow")),1.f);
    if (!key.ends_with("_dif")) return v();
    S base=key.substr(0,key.size()-3);
    if (base=="ed/chr_supersonic_eye_") base="ed/chr_sonic_eye_";
    auto n=images.find(base+"nrm"), s=images.find(base+"spc");
    if (s==images.end()) return v();
    auto falloff=images.find(base+"fal");
    if (mode==22) falloff=images.find("ed/em_enve_boke");
    if (mode==34 || base=="ed/em_boss_egb_mbl_") falloff=images.find("ed/em_enve_pin");
    if (mode==23 && material==5) falloff=images.find("ed/chr_sonic_white_ref");
    if (mode==23 && material>=6)
        falloff=images.find(material==7 ? "ed/chr_sonic_ring_ref" : "ed/chr_sonic_red_ref");
    // Normal modes 1 and 2 are reserved. The gun and clear parts
    // carry an extra per-texel gloss texture in this slot.
    float normal=n==images.end() ? 2.f : 1.f;
    if (mode==34 || base=="ed/em_boss_egb_mbl_")
        if (auto gloss=images.find(base+"spp");gloss!=images.end()) normal=float(gloss->second);
    return XMVectorSet(n==images.end() ? 0.f : float(n->second),float(s->second),
                       normal,falloff==images.end() ? 0.f : float(falloff->second));
}
