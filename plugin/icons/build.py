"""python3 build.py: draws ../assets/icons.png, 8 x 8 icons of 320 x 194 pixels, weapons 1 to 64. Needs node with playwright."""
import base64, os, subprocess, tempfile
import icons
here = os.path.dirname(os.path.abspath(__file__)); W, H = 320, 194
font = base64.b64encode(open(os.path.join(here, '../assets/ChakraPetch-Bold.ttf'), 'rb').read()).decode()
missing = [n for n in range(1, 65) if n not in icons.I]
assert not missing, missing
html = ('<style>@font-face{font-family:"Chakra Petch";font-weight:700;src:url(data:font/ttf;base64,%s)}body{margin:0}'
        'svg{position:absolute;width:%dpx;height:%dpx}</style>' % (font, W, H))
for n in range(1, 65):
    html += '<svg viewBox="0 0 560 340" style="left:%dpx;top:%dpx">%s</svg>' % ((n - 1) % 8 * W, (n - 1) // 8 * H, icons.I[n])
page = os.path.join(tempfile.mkdtemp(), 'icons.html'); open(page, 'w').write(html)
script = '''const {chromium}=require('playwright');(async()=>{const b=await chromium.launch();
const p=await b.newPage({viewport:{width:%d,height:%d}});await p.goto('file://%s');await p.evaluate(()=>document.fonts.ready);
await p.screenshot({path:'%s',omitBackground:true});await b.close()})()''' % (8 * W, 8 * H, page, os.path.join(here, '../assets/icons.png'))
subprocess.check_call(['node', '-e', script])
