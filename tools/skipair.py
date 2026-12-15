"""Adjust only the three Dark Gaia course actions in the pinned recompiler output."""
from pathlib import Path
import sys,re
root=Path(sys.argv[1])
for n in (120,121):
 p=root/f'ppc_recomp.{n}.cpp'
 s=p.read_text()
 if '// Arcade solo route' in s:continue
 def patch(name,cb):
  global s
  a=s.index('PPC_FUNC_IMPL(__imp__sub_'+name+')')
  b=s.index('\n}',a)
  s=s[:a]+cb(s[a:b])+s[b:]
 def table(f):
  # With the six entries Air1, Run1, Air2, Run2, Air3, Run3, use +2 for run 1 and 2.
  f,m=re.subn(r'(r11.s64 = r11.s64 \+ -(?:2044|2068);[^;]+;\s*// addi r11,r11,4\s*)r11.s64 = r11.s64 \+ 4;',r'\1// Arcade solo route, including asynchronous archive preload\n\tr11.s64 += (ctx.r10.u32 == 4 || ctx.r10.u32 == 12) ? 8 : 4;',f)
  assert m==(2 if n==120 else 1)
  return f
 def action(f):
  pat='r31.s64 = r11.s64 + 1;\n\t// bl 0x82dfa0b0'
  assert f.count(pat)==1
  return f.replace(pat,'// Arcade solo route. Course 5 still sends the original stage-end message.\n\tr31.s64 = r11.s64 + ((r11.u32 == 1 || r11.u32 == 3) ? 2 : 1);\n\t// bl 0x82dfa0b0')
 if n==120:patch('82A64A98',table)
 else:patch('82A663D0',table);patch('82A6E770',action)
 p.write_text(s)
 print(n,s.count('// Arcade solo route'))
