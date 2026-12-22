// SPDX-License-Identifier: BSD-2-Clause
#include "ui.hpp"

#include <string>

namespace farmd {
namespace {

const char kStyle[] = R"CSS(
body{font:14px/1.4 system-ui,sans-serif;margin:0;background:#14171c;color:#d8dde6}
header{padding:10px 16px;background:#1d222b;display:flex;gap:16px;align-items:baseline}
h1{font-size:16px;margin:0}main{padding:12px 16px}small,.dim{color:#8a93a3}
table{border-collapse:collapse;width:100%;margin-bottom:16px}
th,td{text-align:left;padding:4px 8px;border-bottom:1px solid #262c36;vertical-align:middle}th{color:#8a93a3;font-weight:500}
.bar{display:inline-block;width:90px;height:10px;background:#262c36;border-radius:2px;vertical-align:middle;margin-right:6px}
.bar i{display:block;height:100%;border-radius:2px;background:#3fa66b}.bar i.w{background:#d6a23a}.bar i.h{background:#d4574a}
.pill{padding:1px 8px;border-radius:9px;font-size:12px;background:#262c36}
.ok{color:#3fa66b}.warn{color:#d6a23a}.bad{color:#d4574a}
button{background:#262c36;color:#d8dde6;border:1px solid #3a4250;border-radius:3px;padding:1px 8px;cursor:pointer}
input{background:#14171c;color:#d8dde6;border:1px solid #3a4250;border-radius:3px;padding:2px 6px}
code{font:12px ui-monospace,monospace}
)CSS";

const char kNodeHead[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><title>farmd</title>
<meta name="viewport" content="width=device-width,initial-scale=1"><style>)HTML";

const char kNodeBody[] = R"HTML(</style></head><body>
<header><h1>farmd <span id="node" class="dim"></span></h1><span id="state" class="pill"></span><small id="ver"></small>
<small id="age"></small><span style="flex:1"></span><span id="tokbox" hidden><input id="tok" type="password" placeholder="token" size="18"></span></header>
<main>
<table id="load"><tr><th>cpu</th><th>memory</th><th>disk</th><th>jobs</th><th>backlog</th><th>back-pressure</th></tr><tr id="loadrow"></tr></table>
<h3>Running</h3><table id="running"></table>
<h3>Queued</h3><table id="queued"></table>
<h3>Capabilities</h3><pre id="caps" class="dim"></pre>
</main>
<script>
"use strict";
const $=id=>document.getElementById(id);
const ctl=new URLSearchParams(location.search).get("controls")==="1";
let token=sessionStorage.getItem("farmd-token")||"";
$("tok").value=token;$("tok").onchange=e=>{token=e.target.value;sessionStorage.setItem("farmd-token",token)};
async function api(path,opt){
  opt=opt||{};opt.headers=Object.assign({},opt.headers);if(token)opt.headers.Authorization="Bearer "+token;
  const r=await fetch(path,opt);
  if(r.status===401){$("tokbox").hidden=false}
  if(!r.ok&&r.status!==429)throw new Error(path+" "+r.status);
  return r.headers.get("content-type").indexOf("json")>=0?r.json():r.text();
}
function bar(v){v=Math.max(0,Math.min(1,v||0));const c=v>.9?"h":v>.75?"w":"";return '<span class="bar"><i class="'+c+'" style="width:'+Math.round(v*100)+'%"></i></span>'+Math.round(v*100)+"%"}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
function age(t){if(!t)return"";const s=Math.max(0,Date.now()/1000-t);return s<90?Math.round(s)+"s":s<5400?Math.round(s/60)+"m":(s/3600).toFixed(1)+"h"}
function rows(ts,run){
  if(!ts.length)return'<tr><td class="dim">none</td></tr>';
  let h="<tr><th>id</th><th>command</th><th>client</th><th>prio</th><th>labels</th><th>"+(run?"running":"waiting")+"</th>"+(ctl?"<th></th>":"")+"</tr>";
  for(const t of ts){
    const lb=Object.entries(t.labels||{}).map(([k,v])=>esc(k+"="+v)).join(" ");
    h+="<tr><td><code>"+esc(t.id)+"</code></td><td>"+esc(t.kind+" "+(t.args||[]).join(" "))+"</td><td>"+esc(t.client)+"</td><td>"+t.priority+"</td><td class='dim'>"+lb+"</td><td>"+age(run?t.started:t.created)+"</td>"+(ctl?'<td><button data-cancel="'+esc(t.id)+'">cancel</button></td>':"")+"</tr>";
  }
  return h;
}
async function refresh(){
  try{
    const [st,caps,run,que]=await Promise.all([api("/v1/status"),api("/v1/capabilities"),api("/v1/tasks?state=running"),api("/v1/tasks?state=queued")]);
    $("node").textContent=caps.node+" ("+caps.os+" "+caps.arch+")";$("ver").textContent="v"+caps.farmd_version;
    const draining=st.draining,acc=st.accepting;
    $("state").textContent=draining?"draining":acc==="run"?"accepting":acc;$("state").className="pill "+(draining?"warn":acc==="run"?"ok":"warn");
    const u=st.utilization||{};
    $("loadrow").innerHTML="<td>"+bar(u.cpu)+"</td><td>"+bar(u.mem)+"</td><td>"+bar(u.disk)+"</td><td>"+st.running+" / "+st.max_running+"</td><td>"+st.backlog.length+" / "+st.backlog.max+"</td><td>"+(st.backlog.length>=st.backlog.max?'<span class="bad">full (429)</span>':u.max>=st.thresholds.reject?'<span class="bad">overloaded (503)</span>':draining?'<span class="warn">draining (503)</span>':'<span class="ok">accepting</span>')+"</td>";
    $("running").innerHTML=rows(run.tasks||[],true);$("queued").innerHTML=rows(que.tasks||[],false);
    $("caps").textContent="kinds: "+(caps.kinds||[]).map(k=>k.name).join(", ")+"\nmax per task: "+JSON.stringify(caps.limits)+"\nfeatures: "+(caps.features||[]).join(", ");
    $("age").textContent="updated "+new Date().toLocaleTimeString();
  }catch(e){$("age").textContent="error: "+e.message}
}
document.addEventListener("click",async e=>{const id=e.target.dataset&&e.target.dataset.cancel;if(id){await api("/v1/tasks/"+id+"/cancel",{method:"POST"}).catch(()=>0);refresh()}});
refresh();setInterval(refresh,3000);
</script></body></html>)HTML";

const char kFleetBody[] = R"HTML(</style></head><body>
<header><h1>farm fleet</h1><small id="sum"></small><small id="age"></small></header>
<main>
<table id="workers"></table>
<h3>Running and queued jobs</h3><table id="jobs"></table>
</main>
<script>
"use strict";
const $=id=>document.getElementById(id);
let controls=false;
function bar(v){v=Math.max(0,Math.min(1,v||0));const c=v>.9?"h":v>.75?"w":"";return '<span class="bar"><i class="'+c+'" style="width:'+Math.round(v*100)+'%"></i></span>'+Math.round(v*100)+"%"}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
function age(t){if(!t)return"";const s=Math.max(0,Date.now()/1000-t);return s<90?Math.round(s)+"s":s<5400?Math.round(s/60)+"m":(s/3600).toFixed(1)+"h"}
function bp(w){const s=w.status;if(s.draining)return'<span class="warn">draining</span>';if(s.backlog.length>=s.backlog.max)return'<span class="bad">full (429)</span>';if(s.utilization.max>=s.thresholds.reject)return'<span class="bad">overloaded (503)</span>';return'<span class="ok">accepting</span>'}
async function act(worker,op,id){await fetch("/api/fleet/action",{method:"POST",body:JSON.stringify({worker:worker,op:op,id:id})});refresh()}
async function refresh(){
  try{
    const f=await (await fetch("/api/fleet")).json();controls=!!f.controls;
    let up=0,run=0,que=0,slots=0,h="<tr><th>worker</th><th>os</th><th>cpu</th><th>memory</th><th>disk</th><th>jobs</th><th>backlog</th><th>state</th>"+(controls?"<th></th>":"")+"</tr>",j="<tr><th>worker</th><th>id</th><th>state</th><th>command</th><th>client</th><th>age</th>"+(controls?"<th></th>":"")+"</tr>";
    for(const w of f.workers){
      if(!w.reachable){h+="<tr><td>"+esc(w.name)+"</td><td colspan='"+(controls?7:6)+"' class='bad'>unreachable: "+esc(w.error||"")+"</td><td></td></tr>";continue}
      up++;const s=w.status,u=s.utilization;run+=s.running;que+=s.backlog.length;slots+=s.max_running;
      h+="<tr><td><b>"+esc(w.name)+"</b></td><td class='dim'>"+esc(w.os||"")+" "+esc(w.arch||"")+"</td><td>"+bar(u.cpu)+"</td><td>"+bar(u.mem)+"</td><td>"+bar(u.disk)+"</td><td>"+s.running+" / "+s.max_running+"</td><td>"+s.backlog.length+" / "+s.backlog.max+"</td><td>"+bp(w)+"</td>"+(controls?'<td><button data-w="'+esc(w.name)+'" data-op="'+(s.draining?"undrain":"drain")+'">'+(s.draining?"undrain":"drain")+"</button></td>":"")+"</tr>";
      for(const t of (w.tasks||[]))j+="<tr><td>"+esc(w.name)+"</td><td><code>"+esc(t.id)+"</code></td><td>"+esc(t.state)+"</td><td>"+esc(t.kind+" "+(t.args||[]).join(" "))+"</td><td>"+esc(t.client)+"</td><td>"+age(t.state==="running"?t.started:t.created)+"</td>"+(controls?'<td><button data-w="'+esc(w.name)+'" data-op="cancel" data-id="'+esc(t.id)+'">cancel</button></td>':"")+"</tr>";
    }
    $("workers").innerHTML=h;$("jobs").innerHTML=j;
    $("sum").textContent=up+"/"+f.workers.length+" workers up, "+run+" of "+slots+" job slots busy, "+que+" queued";
    $("age").textContent="updated "+new Date().toLocaleTimeString();
  }catch(e){$("age").textContent="error: "+e.message}
}
document.addEventListener("click",e=>{const d=e.target.dataset;if(d&&d.op)act(d.w,d.op,d.id||"")});
refresh();setInterval(refresh,4000);
</script></body></html>)HTML";

std::string* build(bool fleet) {
  auto* s = new std::string(kNodeHead);
  *s += kStyle;
  *s += fleet ? kFleetBody : kNodeBody;
  if (fleet) {  // the fleet page shares the node head but has its own title
    size_t i = s->find("<title>farmd</title>");
    s->replace(i, 20, "<title>farm fleet</title>");
  }
  return s;
}

}  // namespace

const char* ui_node_page() { static const std::string* p = build(false); return p->c_str(); }
const char* ui_fleet_page() { static const std::string* p = build(true); return p->c_str(); }

}  // namespace farmd
