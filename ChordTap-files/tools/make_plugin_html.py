#!/usr/bin/env python3
"""Web版 chord-player.html からプラグイン用 index.html を作る。
音は Web Audio ではなく JUCE(C++) へ送り、保存は DAW のプロジェクトに入れる。"""
import pathlib, sys

root = pathlib.Path(__file__).resolve().parent.parent
src = (root / "web" / "chord-player.html").read_text(encoding="utf-8")

BRIDGE = r"""
/* ===== JUCE bridge (plugin only) ===== */
const JB=(()=>{const J=window.__JUCE__;if(!J||!J.backend)return null;
 const emit=(n,o)=>{try{J.backend.emitEvent(n,o)}catch(e){}};
 let data={};try{let s=J.initialisationData&&J.initialisationData.state;if(Array.isArray(s))s=s[0];if(s)data=JSON.parse(s)||{}}catch(e){}
 const ls={getItem:k=>k in data?data[k]:null,setItem:(k,v)=>{data[k]=String(v);emit("save",{json:JSON.stringify(data)})},removeItem:k=>{delete data[k];emit("save",{json:JSON.stringify(data)})}};
 const clock={get currentTime(){return performance.now()/1000},state:"running",resume(){}};
 let coll=null;
 const vel=v=>Math.max(1,Math.min(127,Math.round(30+v/0.22*97)));
 return{ls,clock,emit,
  note(m,t,d,v){if(coll){coll.push([m,+t.toFixed(4),+d.toFixed(4),vel(v)]);return}emit("note",{m,w:t-clock.currentTime,d,v:vel(v)})},
  allOff(){emit("alloff",{})},
  collect(fn){coll=[];try{fn()}finally{}const r=coll;coll=null;return r}};})();
"""

EXPORT = r"""
/* ===== MIDI export for drag (plugin only) ===== */
if(JB){let sig="";const exp=()=>{const i=curIdx();if(i<0)return;const x=list[i],s=x.n+"|"+JSON.stringify(VAR[x.n]||{})+"|"+BPM;if(s===sig)return;sig=s;
  const spb=60/BPM;let t=0,beats=0;const ev=JB.collect(()=>{const sv=prevV;x.c.forEach((c,j)=>{schedChord(build(x,j),t,spb);t+=c[2]*spb;beats+=c[2]});prevV=sv});
  JB.emit("midi",{bpm:BPM,beats,name:x.n,ev})};
 setInterval(exp,400);document.documentElement.classList.add("plugin")}
"""

CSS = r"""
<style>
/* plugin window tweaks */
html{background:#000}
html.plugin body{overscroll-behavior:none}
</style>
"""

def rep(s, a, b, count=1):
    if s.count(a) < 1:
        sys.exit("pattern not found: " + a[:60])
    return s.replace(a, b) if count == 0 else s.replace(a, b, count)

out = src
out = rep(out, "<script>", "<script>" + BRIDGE, 1)
out = rep(out, "localStorage.", "JB.ls.", 0)
out = rep(out, "function ensure(){", "function ensure(){if(JB){ctx=JB.clock;return}", 1)
out = rep(out, "function note(m,t,d,v){", "function note(m,t,d,v){if(JB){JB.note(m,t,d,v);return}", 1)
out = rep(out, "function stop(){", "function stop(){if(JB)JB.allOff();", 1)
i = out.rfind("draw(0);\n}")
if i < 0: sys.exit("draw(0) block end not found")
i += len("draw(0);\n")
out = out[:i] + EXPORT + out[i:]
out = rep(out, "</head>", CSS + "</head>", 1)

# どの環境でも文字化けしないよう、ASCII だけにする
import re
def js_esc(t):
    o=[]
    for ch in t:
        c=ord(ch)
        if c<128: o.append(ch)
        elif c<0x10000: o.append("\\u%04x"%c)
        else:
            c-=0x10000; o.append("\\u%04x\\u%04x"%(0xD800+(c>>10),0xDC00+(c&0x3FF)))
    return "".join(o)
def css_esc(t): return "".join(ch if ord(ch)<128 else "\\%x "%ord(ch) for ch in t)
def html_esc(t): return "".join(ch if ord(ch)<128 else "&#x%x;"%ord(ch) for ch in t)
parts=re.split(r"(<script[^>]*>.*?</script>|<style[^>]*>.*?</style>)",out,flags=re.S)
out="".join(js_esc(x) if x.startswith("<script") else css_esc(x) if x.startswith("<style") else html_esc(x) for x in parts)
assert all(ord(c)<128 for c in out)

dst = root / "Resources" / "index.html"
dst.parent.mkdir(exist_ok=True)
dst.write_text(out, encoding="utf-8")
print("wrote", dst, len(out))
