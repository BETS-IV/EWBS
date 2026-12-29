"""Convert the supplied DDS assets to alpha-preserving, mipmapped BC3 game textures.
Usage: python tools/import-user-art.py path/to/ModReadyBloodPools.zip 'path/to/Bloody Footprints.dds'
The existing three procedural pools are kept. No game textures are overwritten.
"""
import importlib.util
from pathlib import Path
from io import BytesIO
from zipfile import ZipFile
import sys
from PIL import Image, ImageDraw
base=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location("pools",base/"generate-pools.py")
pools=importlib.util.module_from_spec(spec);spec.loader.exec_module(pools)
out=pools.OUT

def square(im, size, fill):
    im=im.convert("RGBA")
    bounds=im.getchannel("A").getbbox()
    if not bounds: raise ValueError("Empty alpha channel")
    im=im.crop(bounds)
    factor=size*fill/max(im.size)
    im=im.resize(tuple(max(1,round(x*factor)) for x in im.size),Image.Resampling.LANCZOS)
    canvas=Image.new("RGBA",(size,size))
    canvas.paste(im,((size-im.width)//2,(size-im.height)//2))
    return canvas

def main():
    with ZipFile(sys.argv[1]) as z:
        for i in range(1,11):
            name=next(n for n in z.namelist() if Path(n).name==f"Blood Pool {i}.dds")
            with Image.open(BytesIO(z.read(name))) as im:
                pools.save_dds(square(im,512,.80),out/f"ewbs_pool_{i+3:02d}.dds")
    with Image.open(sys.argv[2]) as im:
        # left upper, left lower, right upper, right lower. Original marks point toward the top.
        assert im.size==(683,512),im.size
        for i,box in enumerate(((0,0,298,185),(0,185,298,512),(298,0,683,280),(298,280,683,512)),1):
            pools.save_dds(square(im.crop(box),256,.84),out/f"ewbs_foot_{i:02d}.dds")
    files=sorted(out.glob("ewbs_pool_*.dds"))+sorted(out.glob("ewbs_foot_*.dds"))
    preview=Image.new("RGB",(5*165,4*185),(153,145,128))
    draw=ImageDraw.Draw(preview)
    for i,p in enumerate(files):
        with Image.open(p) as im:
            im.load(); assert im.mode=="RGBA"
            im.thumbnail((150,150))
            x=(i%5)*165+7;y=(i//5)*185+4
            preview.paste(im,(x,y),im)
            draw.text((x,y+154),p.stem.replace("ewbs_",""),fill=(30,22,18))
    preview.save(base.parent/"POOL_ART_PREVIEW.png")
if __name__=="__main__":main()
