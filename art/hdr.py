import struct,sys
def header(path):
    b=open(path,'rb').read();nl=b.index(b'\n');p=nl+1
    u32=lambda:struct.unpack_from('<I',b,p)[0]
    ver,=struct.unpack_from('<I',b,p);p+=4;endian=b[p];p+=1;user,nb,bsver=struct.unpack_from('<III',b,p);p+=12
    ss=[]
    for k in range(3+(bsver>=103)):
        n=b[p];ss.append(b[p+1:p+1+n]);p+=1+n
    nt,=struct.unpack_from('<H',b,p);p+=2;types=[]
    for _ in range(nt):
        n,=struct.unpack_from('<I',b,p);types.append(b[p+4:p+4+n].decode());p+=4+n
    bt=struct.unpack_from('<%dH'%nb,b,p);p+=2*nb
    bs=struct.unpack_from('<%dI'%nb,b,p);p+=4*nb
    ns,mx=struct.unpack_from('<II',b,p);p+=8;strs=[]
    for _ in range(ns):
        n,=struct.unpack_from('<I',b,p);strs.append(b[p+4:p+4+n].decode('cp1252'));p+=4+n
    ng,=struct.unpack_from('<I',b,p);p+=4+4*ng
    blocks=[];q=p
    for i in range(nb): blocks.append((types[bt[i]],b[q:q+bs[i]]));q+=bs[i]
    return dict(head=b[:nl+1],ver=hex(ver),user=user,bsver=bsver,hstr=ss,strings=strs,maxlen=mx,blocks=blocks,footer=b[q:])
if __name__=='__main__':
    h=header(sys.argv[1])
    print(h['head'],h['ver'],h['user'],h['bsver'],h['hstr'],h['strings'],h['maxlen'])
    for i,(t,d) in enumerate(h['blocks']): print(i,t,len(d))
    print('footer',h['footer'].hex())
