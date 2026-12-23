import sys,zlib,struct,collections
from pathlib import Path
def get(path):
 b=Path(path).read_bytes()
 rd=lambda f,x: struct.unpack_from('>'+f,b,x)
 n,k=rd('HH',48)
 off=rd('I',32)[0]
 sh=[rd('10I',off+40*i) for i in range(n)]
 def unpack(s):
  if s[1]==8: return b''
  d=b[s[4]:s[4]+s[5]]
  if s[2]&0x8000000:
   u=zlib.decompress(d[4:])
   assert len(u)==struct.unpack('>I',d[:4])[0]
   return u
  return d
 sec=[unpack(s) for s in sh]
 name=lambda i,y: sec[i][y:].split(b'\0')[0].decode()
 names=[name(k,s[0]) for s in sh]
 t=names.index('.symtab'); syms=[(name(sh[t][6],x),a,l,f,h) for x,a,l,f,_,h in struct.iter_unpack('>IIIBBH',sec[t])]
 return b,sh,names,sec,syms
if __name__=='__main__':
 b,sh,names,sec,syms=get(sys.argv[1])
 for i,s in enumerate(sh):
  print(i,names[i],hex(s[3]),len(sec[i]),hex(s[1]))
  if 'wups' in names[i] or s[1]==0x80000004 or 'import_' in names[i] or 'hook' in names[i] or 'load' in names[i]:
   if s[1]==4:
    for a,j,t in struct.iter_unpack('>IIi',sec[i]):print(hex(a),j&255,syms[j>>8],hex(t))
   elif s[1]==1 and 'meta' in names[i]: print(sec[i])
   else: print(sec[i][:300].hex(' ',4),repr(sec[i][:100]))
 for j,(s,a,l,f,h) in enumerate(syms):
  if 'all' in sys.argv or 'hook' in s.lower() or 'notif' in s.lower() or 'memalloc' in s.lower() or 'real_' in s.lower() or 'wups_' in s.lower():print(j,s,hex(a),l,hex(f),h)

