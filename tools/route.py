from pathlib import Path
import sys
pp=Path(sys.argv[1])
def edit(n,fn,old,new):
 p=pp/f'ppc_recomp.{n}.cpp'
 s=p.read_text()
 a=s.index('PPC_FUNC_IMPL(__imp__sub_82'+fn+') {')
 end=s.index('\n}',a)
 body=s[a:end]
 assert body.count(old)==1,(fn,old)
 p.write_text(s[:a]+body.replace(old,new)+s[end:])
# Keep the trigger for the shield approach, retire the partner before its camera / hits.
edit(128,'ACE5C8','// li r4,6\n\tctx.r4.s64 = 6;', '''// Solo Gaia: finish Approach as soon as the shield becomes interactive.
    ctx.r3.u64 = r28.u64;
    sub_8277C778(ctx,base);
    ctx.r4.s64=11;
    goto loc_82ACE8B4;''')
edit(126,'ABF158','// cmplwi cr6,r11,13','''// Solo Gaia: commands 3/4 attack the partner, 5 returns to it and 10 requests a punch.
    // Retain Rotate-to-Sonic (6), timed waits (0), rock (1) and laser (2).
    if (r11.u32==3 || r11.u32==4 || r11.u32==5 || r11.u32==10) {
        PPC_STORE_U32(r31.u32+336, PPC_LOAD_U32(r31.u32+336)+4);
        PPC_STORE_U32(r31.u32+340,0);
        goto loc_82ABF390;
    }
    // cmplwi cr6,r11,13''')
edit(126,'ABF158','// lwz r11,572(r31)\n\tr11.u64 = PPC_LOAD_U32(r31.u32 + 572);\n\t// cntlzw r11,r11','''// Practice uses the same cleared-shield branch without editing the live target list.
    r11.u64 = PPC_LOAD_U32(r31.u32 + 572);
    { extern bool PracticeTitan(unsigned); if(PracticeTitan(r31.u32))r11.u64=0; }
    // cntlzw r11,r11''')


# In exposed Wait, maintain collision and animation, never send the request for Hidden.
edit(129,'ADEE98','if (cr6.gt) goto loc_82ADEFA8;', '''// Solo Gaia: no timed retreat. Damage/death messages still transition naturally.
    goto loc_82ADEFA8;''')


# Return a damaged survivor to the same exposed idle as ComeOut. Preserve lethal-hit events.
edit(129,'ADDE90','ctx.r4.s64 = r11.s64 + -17900;', '''// Wait, from the game's ComeOut completion path, instead of Hidden.
    ctx.r4.u64 = 0x82037304u;''')



# Reuse the original stage-success message, including guest reference counting and stack layout.
# Extract only the dispatch block. Never enter the QTE or Guard states to post the result.
guest=(pp/'ppc_recomp.127.cpp').read_text().split('PPC_FUNC_IMPL(__imp__sub_82AC6710) {')[1].split('\n}')[0]
head=guest[:guest.index('// mr r28,r3')]
dispatch=guest[guest.index('// addi r3,r1,128'):guest.index('// li r11,7')]
tail=guest[guest.index('// addi r1,r1,240'):]
assert 'sub_8259D1D8' in dispatch and 'sub_82E61A78' in dispatch and 'sub_82512CE8' in dispatch
mark='PPC_FUNC_IMPL(__imp__sub_82ABF158) {'
p=pp/'ppc_recomp.126.cpp'
s=p.read_text()
assert s.count(mark)==1
s=s.replace(mark,'static void SoloGaiaRank(PPCContext& ctx, uint8_t* base) {'+head+"""
    r31.u64 = ctx.r3.u64;
    f31.f64 = 0.0;
    """+dispatch+tail+'\n}\n\n'+mark)
p.write_text(s)
edit(126,'ABF158','// bl 0x82ab7db8',"""// The Titan controller owns the shield director from the last head through the result.
    {
        extern int SoloTitanState(unsigned);
        const int status = SoloTitanState(r31.u32);
        if(status==2) {
            PPC_STORE_U8(r31.u32+353,0);
            ctx.r3.u64=r31.u64;
            SoloGaiaRank(ctx,base);
        }
        if(status) goto loc_82ABF390;
    }
    // bl 0x82ab7db8""")
edit(126,'ABF158','// li r11,5\n\tr11.s64 = 5;',"""// Hold this exact shield scene. No CloseBarrier, QTE, Guard or final charge.
    { extern void SoloTitanBegin(unsigned); SoloTitanBegin(r31.u32); }
    goto loc_82ABF390;""")

# Drive the game's Super Sonic gauge. The displayed frame is the health percentage.
edit(111,'98B578','// lwz r11,192(r31)', '''{
        extern float TitanGauge();
        extern void TitanShieldGauge(float);
        float health=TitanGauge();
        // AC20 writes the current fill (248) while the CSD animates toward
        // the target (240). B498 retains its settled percentage at 244.
        unsigned state=PPC_LOAD_U32(r31.u32+192);
        if(health<0 && (state==2 || state==3) && PPC_LOAD_U32(r31.u32+212)){
            temp.u32 = PPC_LOAD_U32(r31.u32+(state==3 ? 248 : 244));
            TitanShieldGauge(temp.f32);
        }
        if(health>=0 && PPC_LOAD_U32(r31.u32+192)>=2 && PPC_LOAD_U32(r31.u32+192)<=3 && PPC_LOAD_U32(r31.u32+212)){
            ctx.r3.u32=r31.u32+212;
            sub_830BA228(ctx,base);
            if(ctx.r3.u32){
                ctx.f1.f64=health;
                sub_830BA488(ctx,base);
            }
            goto loc_8298B71C;
        }
    }
    // lwz r11,192(r31)''')
