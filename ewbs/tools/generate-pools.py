"""Generate EWBS's original stylized pool textures from mathematical shapes.

No game/third-party pixels are read. Requires Python, NumPy, Pillow (DDS BC3 encoder).
A full mip pyramid avoids shimmer when viewed at Door Kickers 2's normal zoom.
"""
from pathlib import Path
from io import BytesIO
import struct
import numpy as np
from PIL import Image
OUT = Path(__file__).resolve().parents[1] / "mod" / "textures" / "fx"
N = 512

def clamp(x): return np.clip(x, 0, 1)

def smooth(a,b,x):
    t=clamp((x-a)/(b-a))
    return t*t*(3-2*t)

def make(seed):
    r=np.random.default_rng(seed)
    yy,xx=np.mgrid[0:N,0:N].astype(np.float32)
    x=(xx+0.5-N/2)/(N/2); y=(yy+0.5-N/2)/(N/2)
    # Different aspect ratios, wide asymmetric lobes, slight fine edge variation.
    aspect=r.uniform(.80,.98)
    x1=x+r.uniform(-.04,.04); y1=(y+r.uniform(-.04,.04))/aspect
    theta=np.arctan2(y1,x1); radius=np.hypot(x1,y1)
    outline=np.full_like(radius,.76)
    for frequency,amplitude in [(2,.09),(3,.078),(5,.045),(8,.025),(13,.014),(21,.007)]:
        outline+=amplitude*np.cos(frequency*theta+r.uniform(0,2*np.pi))
    outline=np.clip(outline,.56,.89)
    d=outline-radius
    # Soft, thin translucent perimeter; rich, gently mottled interior.
    alpha=smooth(-.012,.020,d)*(.90+.095*smooth(.019,.12,d))
    grain=r.normal(0,1,xx.shape)
    noise=(np.sin(xx*.042+np.sin(yy*.036))*np.cos(yy*.047)+np.sin(xx*.088+yy*.067)*.35)
    rim=np.exp(-((d-.02)/.035)**2)
    body=np.clip(.5+.13*noise+.014*grain,0,1)
    rgb=np.zeros((N,N,4),dtype=np.uint8)
    rgb[...,0]=np.clip(63+22*body+14*rim,0,255)
    rgb[...,1]=np.clip(7+7*body+4*rim,0,255)
    rgb[...,2]=np.clip(8+6*body+3*rim,0,255)
    rgb[...,3]=np.round(alpha*255).astype(np.uint8)
    return Image.fromarray(rgb,"RGBA")

def save_dds(image,path):
    # Pillow's BC3 writer produces one level at a time. Combine the block streams
    # with a legacy DXT5 DDS header and explicit full mipmap-chain metadata.
    levels=[]; im=image
    while True:
        b=BytesIO();im.save(b,format="DDS",pixel_format="DXT5")
        raw=b.getvalue()
        assert raw[:4]==b"DDS " and raw[84:88]==b"DXT5"
        payload=raw[128:]
        expected=max(1,(im.width+3)//4)*max(1,(im.height+3)//4)*16
        assert len(payload)==expected,(im.size,len(payload),expected)
        levels.append(payload)
        if im.width==1 and im.height==1: break
        im=im.resize((max(1,im.width//2),max(1,im.height//2)),Image.Resampling.LANCZOS)
    flags=0x000a1007 # CAPS, HEIGHT, WIDTH, PIXELFORMAT, MIPMAPCOUNT, LINEARSIZE
    header=struct.pack("<7I11I",124,flags,image.height,image.width,len(levels[0]),0,len(levels),*([0]*11))
    pf=struct.pack("<8I",32,4,struct.unpack("<I",b"DXT5")[0],0,0,0,0,0)
    caps=struct.pack("<5I",0x00401008,0,0,0,0)
    path.write_bytes(b"DDS "+header+pf+caps+b"".join(levels))

if __name__=="__main__":
    OUT.mkdir(parents=True,exist_ok=True)
    for i,seed in enumerate((631,728,403),1):
        im=make(seed); p=OUT/f"ewbs_pool_{i:02d}.dds"
        save_dds(im,p)
        with Image.open(p) as check: check.load(); assert check.size==(N,N) and check.mode=="RGBA"
        print(p.name,p.stat().st_size)
