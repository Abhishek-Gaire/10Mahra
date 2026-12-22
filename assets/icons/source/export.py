import cairosvg, os, json, io
from PIL import Image
O="/home/claude/icon/out"
def png(svg, path, size):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    cairosvg.svg2png(url=svg, write_to=path, output_width=size, output_height=size)
def opaque(svg, path, size):  # flatten, no alpha
    b=cairosvg.svg2png(url=svg, output_width=size, output_height=size)
    im=Image.open(io.BytesIO(b)).convert("RGB"); os.makedirs(os.path.dirname(path),exist_ok=True); im.save(path)

# master
png("icon_round_rect.svg", f"{O}/icon_1024_rounded.png", 1024)
opaque("icon_full.svg", f"{O}/icon_1024_square.png", 1024)
os.system(f"cp icon_full.svg {O}/icon_master.svg")

# Linux
for s in [16,22,24,32,48,64,128,256,512]:
    png("icon_round_rect.svg", f"{O}/linux/icons/hicolor/{s}x{s}/apps/nepali-10mahra.png", s)
os.makedirs(f"{O}/linux/icons/hicolor/scalable/apps",exist_ok=True)
os.system(f"cp icon_round_rect.svg {O}/linux/icons/hicolor/scalable/apps/nepali-10mahra.svg")
open(f"{O}/linux/np.com.abhishekgaire.TenMahra.desktop","w").write("""[Desktop Entry]
Type=Application
Name=10 Mahra
GenericName=Card Game
Comment=Nepali trick-taking card game "10" (दस)
Exec=nepali_rl_client --local
Icon=nepali-10mahra
Terminal=false
Categories=Game;CardGame;
""")

# Windows .ico (the matching app.rc.in resource template is kept in the repo)
sizes=[16,24,32,48,64,128,256]
ims=[]
for s in sizes:
    b=cairosvg.svg2png(url="icon_round_rect.svg", output_width=s, output_height=s); ims.append(Image.open(io.BytesIO(b)).convert("RGBA"))
os.makedirs(f"{O}/windows",exist_ok=True)
ims[-1].save(f"{O}/windows/app.ico", sizes=[(s,s) for s in sizes], append_images=ims[:-1])

# macOS .icns (Pillow packs the standard PNG sizes; no OS mask, so rounded)
os.makedirs(f"{O}/macos",exist_ok=True)
Image.open(f"{O}/icon_1024_rounded.png").save(f"{O}/macos/AppIcon.icns")

# iOS (modern single 1024 + legacy full set)
ios=f"{O}/ios/AppIcon.appiconset"; os.makedirs(ios,exist_ok=True)
opaque("icon_full.svg", f"{ios}/icon-1024.png", 1024)
spec=[("iphone",20,[2,3]),("iphone",29,[2,3]),("iphone",40,[2,3]),("iphone",60,[2,3]),
      ("ipad",20,[1,2]),("ipad",29,[1,2]),("ipad",40,[1,2]),("ipad",76,[1,2]),("ipad",83.5,[2])]
images=[]
for idiom,pt,scales in spec:
    for sc in scales:
        px=round(pt*sc); name=f"icon-{pt}@{sc}x-{idiom}.png"
        opaque("icon_full.svg", f"{ios}/{name}", px)
        images.append({"size":f"{pt:g}x{pt:g}","idiom":idiom,"filename":name,"scale":f"{sc}x"})
images.append({"size":"1024x1024","idiom":"ios-marketing","filename":"icon-1024.png","scale":"1x"})
json.dump({"images":images,"info":{"version":1,"author":"xcode"}}, open(f"{ios}/Contents.json","w"), indent=2)

# Android
res=f"{O}/android/res"
dens={"mdpi":1,"hdpi":1.5,"xhdpi":2,"xxhdpi":3,"xxxhdpi":4}
for d,m in dens.items():
    legacy=round(48*m); ad=round(108*m)
    png("icon_round_rect.svg", f"{res}/mipmap-{d}/ic_launcher.png", legacy)
    png("icon_circle.svg", f"{res}/mipmap-{d}/ic_launcher_round.png", legacy)
    png("icon_fg.svg", f"{res}/mipmap-{d}/ic_launcher_foreground.png", ad)
    os.makedirs(f"{res}/mipmap-{d}",exist_ok=True); Image.open("mono_1024.png").resize((ad,ad),Image.LANCZOS).save(f"{res}/mipmap-{d}/ic_launcher_monochrome.png")
png("icon_round_rect.svg", f"{O}/android/play_store_512.png", 512)
os.makedirs(f"{res}/mipmap-anydpi-v26",exist_ok=True)
open(f"{res}/mipmap-anydpi-v26/ic_launcher.xml","w").write('''<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@color/ic_launcher_background"/>
    <foreground android:drawable="@mipmap/ic_launcher_foreground"/>
    <monochrome android:drawable="@mipmap/ic_launcher_monochrome"/>
</adaptive-icon>
''')
os.system(f"cp {res}/mipmap-anydpi-v26/ic_launcher.xml {res}/mipmap-anydpi-v26/ic_launcher_round.xml")
os.makedirs(f"{res}/values",exist_ok=True)
open(f"{res}/values/ic_launcher_background.xml","w").write('<?xml version="1.0" encoding="utf-8"?>\n<resources>\n    <color name="ic_launcher_background">#C8102E</color>\n</resources>\n')

# raylib client window icon + web favicon
png("icon_round_rect.svg", f"{O}/raylib/window_icon_256.png", 256)
png("icon_round_rect.svg", f"{O}/web/favicon-32.png", 32)
png("icon_round_rect.svg", f"{O}/web/apple-touch-icon.png", 180)
os.system(f"cp icon_round_rect.svg {O}/web/favicon.svg")
