// Included in Rig. D21 is baked once from the approved studio timeline at 60 Hz.
// The clip order is direct XXO, right parry and mirrored left parry.
static constexpr int PunchFrames = 16, SpinFrames = 48, RecoveryFrames = 10;
static constexpr int KickStart = 2 * PunchFrames, ComboFrames = KickStart + SpinFrames + RecoveryFrames;
// Zero-based studio frames. Convert to the local move clock on a delayed link.
static constexpr int FistContact[2] = {6,20};
static constexpr int SlashLaunch[2] = {47,59}, SlashContact[2] = {49,61};
static_assert(SlashContact[1] < KickStart + SpinFrames);
static constexpr int ParryFrames = 24, StudioFrames = ComboFrames + 2 * ParryFrames;
vector<M> authored;
void readStudio(File &f)
{
    if(f.n()!=51021 || f.n()!=N || f.n()!=StudioFrames)
        throw runtime_error("Incompatible Titan motion pack");
    for(const auto &bone:name)
        if(f.text()!=bone)
            throw runtime_error("Titan motion skeleton mismatch");
    auto rows=f.many<XMFLOAT4>(StudioFrames*N*3);
    authored.resize(StudioFrames*N);
    for(size_t i=0;i<authored.size();++i)
    {
        auto row=rows.data()+i*3;
        const M pose=XMMatrixTranspose(M(XMLoadFloat4(row), XMLoadFloat4(row+1), XMLoadFloat4(row+2),
            XMVectorSet(0,0,0,1)));
        if(XMMatrixIsNaN(pose) || XMMatrixIsInfinite(pose)) throw runtime_error("Invalid Titan pose");
        authored[i]=pose;
    }
}
