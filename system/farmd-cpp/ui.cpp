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
.bar{position:relative}.bar b{position:absolute;top:-2px;bottom:-2px;width:2px;background:#d8dde6;opacity:.75}
.neu{color:#9fb4d0}tr.stale{opacity:.55}
.bar i{display:block;height:100%;border-radius:2px;background:#3fa66b}.bar i.w{background:#d6a23a}.bar i.h{background:#d4574a}
.pill{padding:1px 8px;border-radius:9px;font-size:12px;background:#262c36}
.ok{color:#3fa66b}.warn{color:#d6a23a}.bad{color:#d4574a}
button{background:#262c36;color:#d8dde6;border:1px solid #3a4250;border-radius:3px;padding:1px 8px;cursor:pointer}
input{background:#14171c;color:#d8dde6;border:1px solid #3a4250;border-radius:3px;padding:2px 6px}
code{font:12px ui-monospace,monospace}
.pb{display:inline-flex;width:220px;height:12px;background:#262c36;border-radius:2px;overflow:hidden;vertical-align:middle}
.pb i{display:block;height:100%}.pb .b{background:#3fa66b}.pb .r{background:#4f8fd6}.pb .f{background:#d4574a}.pb .k{background:#d6a23a}
.run{border:1px solid #262c36;border-radius:4px;padding:8px 12px;margin-bottom:14px;background:#181c23}.run.stale{opacity:.6}
.run h3{margin:0 0 6px;font-size:15px}.steps{display:flex;gap:4px;margin:6px 0;flex-wrap:wrap}
.step{padding:2px 10px;border-radius:9px;font-size:12px;background:#262c36;color:#8a93a3}.step.done{color:#3fa66b}.step.cur{background:#2d4a73;color:#e8eefc}.step.cur.bad{background:#7a2c25}
.legend i{display:inline-block;width:9px;height:9px;margin:0 3px 0 10px;border-radius:2px}
.run table{margin-bottom:8px}.num{text-align:right;font-variant-numeric:tabular-nums}
)CSS";

const char kNodeHead[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><title>farmd</title>
<meta name="viewport" content="width=device-width,initial-scale=1"><style>)HTML";

const char kNodeBody[] = R"HTML(</style></head><body>
<header><h1>farmd <span id="node" class="dim"></span></h1><span id="state" class="pill"></span><small id="ver"></small>
<small id="age"></small><span style="flex:1"></span><span id="tokbox" hidden><input id="tok" type="password" placeholder="token" size="18"></span></header>
<main>
<table id="load"><tr><th>cpu</th><th>memory</th><th>disk</th><th>jobs</th><th>backlog</th><th>back-pressure</th></tr><tr id="loadrow"></tr></table>
<div id="stor" class="dim"></div>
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
function sz(n){n=+n||0;const u=["B","KiB","MiB","GiB","TiB"];let i=0;while(n>=1024&&i<4){n/=1024;i++}return (i?n.toFixed(n<10?1:0):n)+" "+u[i]}
const prevIO={},rates={};
function stor(s,key){const g=s.storage;if(!g)return"";key=key||"self";const now=Date.now()/1000;
  if(g.io_read_bytes!==undefined){const p=prevIO[key];if(p&&now>p.t)rates[key]={r:Math.max(0,(g.io_read_bytes-p.r)/(now-p.t)),w:Math.max(0,(g.io_write_bytes-p.w)/(now-p.t))};prevIO[key]={t:now,r:g.io_read_bytes,w:g.io_write_bytes}}
  const f=g.disk_total?g.disk_free/g.disk_total:1,rt=rates[key];
  const io=g.io_read_bytes===undefined?"":"disk I/O "+(rt?"read "+sz(rt.r)+"/s, write "+sz(rt.w)+"/s":"measuring")+"; since boot read "+sz(g.io_read_bytes)+", written "+sz(g.io_write_bytes)+"; ";
  return '<span class="'+(f<.1?"bad":f<.2?"warn":"")+'">'+sz(g.disk_free)+" free</span> of "+sz(g.disk_total)+' <span class="dim">('+io+"task store "+sz(g.state_bytes)+", task output "+sz(g.task_output_bytes)+")</span>"}
function bar(v,peak,tip){v=Math.max(0,Math.min(1,v||0));const c=v>.9?"h":v>.75?"w":"";const pk=peak===undefined?"":'<b style="left:'+Math.round(Math.max(0,Math.min(1,peak||0))*100)+'%"></b>';return '<span class="bar"'+(tip?' title="'+tip+'"':"")+'><i class="'+c+'" style="width:'+Math.round(v*100)+'%"></i>'+pk+'</span>'+Math.round(v*100)+"%"}
function mean(u,k){const m=u&&u.mean_1m;return m&&typeof m[k]==="number"?m[k]:((u&&u[k])||0)}
function peak(u,k){const n=u&&u.now;return n&&typeof n[k]==="number"?n[k]:((u&&u[k])||0)}
function pc(v){return Math.round((v||0)*100)+"%"}
function ubar(u,k){u=u||{};const m=u.mean_5m&&typeof u.mean_5m[k]==="number"?", 5m mean "+pc(u.mean_5m[k]):"";return bar(mean(u,k),peak(u,k),"charted: 1m mean "+pc(mean(u,k))+"; marker: now "+pc(peak(u,k))+m)}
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
    $("loadrow").innerHTML="<td>"+ubar(u,"cpu")+"</td><td>"+ubar(u,"mem")+"</td><td>"+ubar(u,"disk")+"</td><td>"+st.running+" / "+st.max_running+"</td><td>"+st.backlog.length+" / "+st.backlog.max+"</td><td>"+(st.backlog.length>=st.backlog.max?'<span class="bad">full (429)</span>':draining?'<span class="warn">draining (503)</span>':acc==="reject"?'<span class="bad">refusing new work (503)</span>':Math.max(mean(u,"cpu"),mean(u,"mem"),mean(u,"io"))>.8?'<span class="neu">busy</span>':'<span class="ok">accepting</span>')+"</td>";
    $("stor").innerHTML="storage: "+stor(st,"self");
    $("running").innerHTML=rows(run.tasks||[],true);$("queued").innerHTML=rows(que.tasks||[],false);
    $("caps").textContent="kinds: "+(caps.kinds||[]).map(k=>k.name).join(", ")+"\nmax per task: "+JSON.stringify(caps.limits)+"\nfeatures: "+(caps.features||[]).join(", ");
    $("age").textContent="updated "+new Date().toLocaleTimeString();
  }catch(e){$("age").textContent="error: "+e.message}
}
document.addEventListener("click",async e=>{const id=e.target.dataset&&e.target.dataset.cancel;if(id){await api("/v1/tasks/"+id+"/cancel",{method:"POST"}).catch(()=>0);refresh()}});
refresh();setInterval(refresh,3000);
</script></body></html>)HTML";

const char kFleetBody[] = R"HTML(</style></head><body>
<header><h1>farm fleet</h1><small id="sum"></small><small id="age"></small><span style="flex:1"></span><small class="dim">read-only view; <span id="url"></span></small><span id="tokbox" hidden><input id="tok" type="password" placeholder="controls token" size="16"></span></header>
<main>
<div id="builds"></div>
<div id="fstor"></div>
<div id="cache" class="dim"></div>
<table id="workers"></table>
<h3>Running and queued jobs</h3><table id="jobs"></table>
</main>
<script>
"use strict";
const $=id=>document.getElementById(id);
let controls=false;
function sz(n){n=+n||0;const u=["B","KiB","MiB","GiB","TiB"];let i=0;while(n>=1024&&i<4){n/=1024;i++}return (i?n.toFixed(n<10?1:0):n)+" "+u[i]}
const prevIO={},rates={};
function stor(s,key){const g=s.storage;if(!g)return"";key=key||"self";const now=Date.now()/1000;
  if(g.io_read_bytes!==undefined){const p=prevIO[key];if(p&&now>p.t)rates[key]={r:Math.max(0,(g.io_read_bytes-p.r)/(now-p.t)),w:Math.max(0,(g.io_write_bytes-p.w)/(now-p.t))};prevIO[key]={t:now,r:g.io_read_bytes,w:g.io_write_bytes}}
  const f=g.disk_total?g.disk_free/g.disk_total:1,rt=rates[key];
  const io=g.io_read_bytes===undefined?"":"disk I/O "+(rt?"read "+sz(rt.r)+"/s, write "+sz(rt.w)+"/s":"measuring")+"; since boot read "+sz(g.io_read_bytes)+", written "+sz(g.io_write_bytes)+"; ";
  return '<span class="'+(f<.1?"bad":f<.2?"warn":"")+'">'+sz(g.disk_free)+" free</span> of "+sz(g.disk_total)+' <span class="dim">('+io+"task store "+sz(g.state_bytes)+", task output "+sz(g.task_output_bytes)+")</span>"}
function bar(v,peak,tip){v=Math.max(0,Math.min(1,v||0));const c=v>.9?"h":v>.75?"w":"";const pk=peak===undefined?"":'<b style="left:'+Math.round(Math.max(0,Math.min(1,peak||0))*100)+'%"></b>';return '<span class="bar"'+(tip?' title="'+tip+'"':"")+'><i class="'+c+'" style="width:'+Math.round(v*100)+'%"></i>'+pk+'</span>'+Math.round(v*100)+"%"}
function mean(u,k){const m=u&&u.mean_1m;return m&&typeof m[k]==="number"?m[k]:((u&&u[k])||0)}
function peak(u,k){const n=u&&u.now;return n&&typeof n[k]==="number"?n[k]:((u&&u[k])||0)}
function pc(v){return Math.round((v||0)*100)+"%"}
function ubar(u,k){u=u||{};const m=u.mean_5m&&typeof u.mean_5m[k]==="number"?", 5m mean "+pc(u.mean_5m[k]):"";return bar(mean(u,k),peak(u,k),"charted: 1m mean "+pc(mean(u,k))+"; marker: now "+pc(peak(u,k))+m)}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
function age(t){if(!t)return"";const s=Math.max(0,Date.now()/1000-t);return s<90?Math.round(s)+"s":s<5400?Math.round(s/60)+"m":(s/3600).toFixed(1)+"h"}
function bp(w){const st=w.state||"accepting",s=w.status||{};let h;
  if(st==="draining")h='<span class="warn">draining</span>';
  else if(st==="full")h='<span class="bad">full (429)</span>';
  else if(st==="overloaded")h='<span class="bad" title="refusing new work (sustained)">overloaded (503) - refusing new work for '+w.refusing_for+'s</span>';
  else if(st==="busy")h='<span class="neu" title="high utilization (1m mean) but still accepting work">busy</span>';
  else h='<span class="ok">accepting</span>';
  if(s.accepting==="reject"&&st!=="overloaded"&&st!=="draining"&&st!=="full")h+=' <span class="dim" title="refusing for '+w.refusing_for+'s; shown as overloaded after a sustained minute">(refusing '+w.refusing_for+'s)</span>';
  return h}
let token=sessionStorage.getItem("fleet-token")||"";
async function act(worker,op,id){const h={};if(token)h.Authorization="Bearer "+token;const r=await fetch("/api/fleet/action",{method:"POST",headers:h,body:JSON.stringify({worker:worker,op:op,id:id})});if(r.status===401){$("tokbox").hidden=false}refresh()}

function dur(s){if(s===null||s===undefined||s<0)return"?";s=Math.round(s);if(s<90)return s+"s";if(s<5400)return Math.round(s/60)+"m";if(s<172800)return(s/3600).toFixed(1)+"h";return Math.round(s/86400)+"d"}
function pbar(m){const t=Math.max(1,m.targets||0),w=x=>(100*(x||0)/t).toFixed(2)+"%";
  return '<span class="pb" title="built '+m.built+', running '+m.running+', failed '+m.failed+', blocked '+m.blocked+' of '+m.targets+'"><i class="b" style="width:'+w(m.built)+'"></i><i class="r" style="width:'+w(m.running)+'"></i><i class="f" style="width:'+w(m.failed)+'"></i><i class="k" style="width:'+w(m.blocked)+'"></i></span>'}
const STEPS=["gc","sync","graph","blockers","advisory","done"];
function stepIndex(r){const s=r.stage;if(s==="finished")return 6;if(s==="building")return r.phase==="advisory"?4:3;const i=STEPS.indexOf(s);return i<0?0:i}
function stepsHtml(r){const cur=stepIndex(r),bad=r.stage==="failed"||r.stage==="interrupted";let h='<div class="steps">';
  STEPS.forEach((n,i)=>{const lab=n==="blockers"?"building blockers (base, desktop)":n==="advisory"?"advisory (everything)":n==="done"?"finished":n;
    let c="step";if(i<cur)c+=" done";else if(i===cur&&!bad&&r.stage!=="finished")c+=" cur";else if(i===cur&&bad)c+=" cur bad";
    h+='<span class="'+c+'">'+(i<cur?"&#10003; ":"")+esc(lab)+"</span>"});
  if(bad)h+='<span class="step cur bad">'+esc(r.stage)+(r.exit_status!==undefined?" (exit "+r.exit_status+")":"")+"</span>";
  return h+"</div>"}
function runHtml(r){
  const kind=r.command==="ports"?"ports build":r.command==="world"?"world build":"release build";
  const ms=r.manifests||[],g=r.gates||{},age_s=r.age_s||0;
  let h='<div class="run'+(r.stale?" stale":"")+'"><h3>'+kind+' <span class="dim">'+esc((r.commit||"").slice(0,12))+(r.host?" on "+esc(r.host):"")+(r.resumed?" (resumed, "+(r.already_built||0)+" already built)":"")+(r.started?", started "+age(r.started)+" ago":"")+"</span> "
   +(r.stale?'<span class="pill warn" title="the driver has not rewritten its snapshot; showing the last numbers">driver silent '+dur(age_s)+"</span>":r.terminal?'<span class="pill '+(r.stage==="finished"?"ok":"bad")+'">'+esc(r.stage)+"</span>":'<span class="pill ok">running</span>')+"</h3>";
  h+=stepsHtml(r)+(r.detail?'<div class="dim">'+esc(r.detail)+"</div>":"");
  const gl=[["blocking","release blockers"],["advisory","advisory"]].filter(x=>g[x[0]]);
  if(gl.length){h+="<div>";for(const [k,lab] of gl){const x=g[k],eta=x.done?"done":x.eta_s===null||x.eta_s===undefined?"ETA measuring":"ETA ~"+dur(Math.max(0,x.eta_s-(r.live?age_s:0)));
    h+='<span style="margin-right:18px"><b>'+lab+"</b> "+pbar(x)+" "+x.built+"/"+x.targets+(x.failed?' <span class="bad">'+x.failed+" failed</span>":"")+(x.blocked?' <span class="warn">'+x.blocked+" blocked</span>":"")+' <span class="dim">'+eta+"</span></span>"}h+="</div>"}
  if(ms.length){h+='<table><tr><th>manifest</th><th>gate</th><th>ABI</th><th>progress</th><th class="num">built / total</th><th class="num">running</th><th class="num">ready</th><th class="num">waiting</th><th class="num">failed</th><th class="num">blocked</th><th class="num">built/min (10m)</th><th class="num">ETA</th></tr>';
    for(const m of ms){const rem=m.ready+m.running+m.waiting;
      h+="<tr><td><b>"+esc(m.name)+"</b></td><td class='"+(m.gate==="blocking"?"warn":"dim")+"'>"+esc(m.gate)+"</td><td>"+esc(m.abi)+"</td><td>"+pbar(m)+"</td><td class='num'>"+m.built+" / "+m.targets+"</td><td class='num'>"+m.running+"</td><td class='num'>"+m.ready+"</td><td class='num'>"+m.waiting+"</td><td class='num "+(m.failed?"bad":"dim")+"'>"+m.failed+"</td><td class='num "+(m.blocked?"warn":"dim")+"'>"+m.blocked+"</td><td class='num'>"+(m.rate_per_min===null||m.rate_per_min===undefined?"<span class='dim'>measuring</span>":m.rate_per_min)+"</td><td class='num'>"+(rem===0?"<span class='ok'>done</span>":m.eta_s===null||m.eta_s===undefined?"<span class='dim'>?</span>":dur(Math.max(0,m.eta_s-(r.live?age_s:0))))+"</td></tr>"}
    h+='</table><div class="dim legend">bar: <i style="background:#3fa66b"></i>built<i style="background:#4f8fd6"></i>running<i style="background:#d4574a"></i>failed<i style="background:#d6a23a"></i>blocked behind a failure; the rest is ready or waiting on dependencies</div>'}
  const w=r.workers||{},ex=Object.entries(w.excluded||{}),pr=Object.entries(r.parallelism||{});
  if(w.up!==undefined)h+="<div>workers up <b>"+w.up+"</b>"+(w.total?" of "+w.total:"")+(ex.length?' <span class="warn">excluded: '+ex.map(e=>esc(e[0]+" ("+e[1]+")")).join(", ")+"</span>":"")+(w.excluded_text?' <span class="warn">excluded: '+esc(w.excluded_text)+"</span>":"")+((w.low_disk||[]).length?' <span class="warn">low disk: '+w.low_disk.map(esc).join(", ")+"</span>":"")+"</div>";
  if(pr.length){h+='<table><tr><th>parallelism</th><th>cores busy</th><th class="num">ready set width</th><th class="num">free slots</th><th class="num">chunks running</th><th class="num">nodes running</th><th class="num">waiting on deps</th><th></th></tr>';
    for(const [abi,p] of pr){const f=p.cores_total?p.cores_busy/p.cores_total:0,lim=f<.5&&p.ready_width<p.cores_total?'<span class="warn">limited by the dependency graph (ready set is narrow)</span>':f<.5&&p.free_slots>0?'<span class="neu">room to spare, work is ready</span>':"";
      h+="<tr><td>"+esc(abi)+"</td><td>"+bar(f,undefined,p.cores_busy+" of "+p.cores_total+" cores")+" <span class='dim'>"+p.cores_busy+" / "+p.cores_total+"</span></td><td class='num'>"+p.ready_width+"</td><td class='num'>"+p.free_slots+"</td><td class='num'>"+p.chunks_running+"</td><td class='num'>"+p.running_nodes+"</td><td class='num'>"+p.waiting+"</td><td>"+lim+"</td></tr>"}
    h+="</table>"}
  for(const k of ["pool","pool_background"]){const q=r[k];
    if(q)h+="<div class='dim'>task pool"+(k==="pool"?"":" (background)")+": <b>"+(q.depth||0)+"</b> in backlog, "+(q.claimed||0)+" claimed, "+(q.running||0)+" running, "+(q.done||0)+" done"+(q.failed?", <span class='bad'>"+q.failed+" failed</span>":"")+", "+(q.stolen||0)+" stolen"+(q.requeued?", "+q.requeued+" lease requeues":"")+(q.duplicates?", "+q.duplicates+" duplicate results":"")+"</div>"}
  const fr=r.failed_roots||[];
  if(fr.length){h+='<table><tr><th>failed root</th><th>ABI</th><th class="num">blocked dependents</th><th>examples</th><th>worker</th><th>task</th></tr>';
    for(const f of fr)h+="<tr><td><code>"+esc(f.label)+"</code></td><td>"+esc(f.abi)+"</td><td class='num bad'>"+(f.blocks||0)+"</td><td class='dim'>"+(f.examples||[]).map(esc).join(", ")+"</td><td>"+esc(f.worker||"")+"</td><td><code>"+esc(f.task||"")+"</code></td></tr>";
    h+="</table>"}
  return h+"</div>"}
let lastBuilds=null,lastBuildsOk=0;
async function refreshBuilds(){
  try{const r=await fetch("/api/progress");if(!r.ok)throw new Error(r.status);lastBuilds=await r.json();lastBuildsOk=Date.now()/1000}catch(e){}
  const el=$("builds");if(!lastBuilds||!(lastBuilds.runs||[]).length){el.innerHTML="";return}
  const lag=Date.now()/1000-lastBuildsOk,off=lastBuildsOk?Date.now()/1000-lastBuilds.now:0;
  el.innerHTML="<h3>Builds"+(lag>12?' <small class="warn">progress feed unreachable for '+dur(lag)+"; last numbers shown</small>":"")+"</h3>"+lastBuilds.runs.map(r=>{r=Object.assign({},r);if(lag>12)r.age_s=(r.age_s||0)+lag;return runHtml(r)}).join("")}
let polling=false;
async function refresh(){if(polling)return;polling=true;try{await refresh1()}finally{polling=false}}
async function refresh1(){
  try{
    const f=await (await fetch("/api/fleet")).json();controls=!!f.controls;
    let up=0,run=0,que=0,slots=0,h="<tr><th>worker</th><th>version</th><th>os</th><th>cpu</th><th>memory</th><th>disk</th><th>storage</th><th>jobs</th><th>backlog</th><th>mesh</th><th>state</th>"+(controls?"<th></th>":"")+"</tr>",j="<tr><th>worker</th><th>id</th><th>state</th><th>command</th><th>client</th><th>age</th>"+(controls?"<th></th>":"")+"</tr>";
    for(const w of f.workers){
      if(!w.reachable){h+="<tr><td><b>"+esc(w.name)+"</b></td><td colspan='"+(controls?10:9)+"'>"+(w.pending?"<span class='dim'>connecting</span> <span class='dim'>"+esc(w.error||"")+"</span>":"<span class='bad'>unreachable</span> <span class='dim'>"+esc(w.note?w.note+" - ":"")+esc(w.error||"")+(w.last_seen_ago?" (last seen "+age(Date.now()/1000-w.last_seen_ago)+" ago)":"")+" after "+w.fail_polls+" failed polls</span>")+"</td></tr>";continue}
      up++;const s=w.status,u=s.utilization;run+=s.running;que+=s.backlog.length;slots+=s.max_running;
      h+="<tr"+(w.stale?" class='stale'":"")+"><td><a href='/worker/"+encodeURIComponent(w.name)+"'><b>"+esc(w.name)+"</b></a></td><td>"+esc(w.version||"")+"</td><td class='dim'>"+esc(w.os||"")+" "+esc(w.arch||"")+"</td><td>"+ubar(u,"cpu")+"</td><td>"+ubar(u,"mem")+"</td><td>"+ubar(u,"disk")+"</td><td>"+stor(s,w.name)+"</td><td>"+s.running+" / "+s.max_running+"</td><td>"+s.backlog.length+" / "+s.backlog.max+"</td><td class='dim'>"+(w.mesh?w.mesh.alive+" up"+(w.mesh.suspect?", <span class='warn'>"+w.mesh.suspect+" suspect</span>":"")+(w.mesh.dead?", <span class='bad'>"+w.mesh.dead+" dead</span>":"")+", owns "+w.mesh.owned:"")+"</td><td>"+bp(w)+(w.stale?" <span class='warn' title='"+esc(w.stale_error||"")+"'>stale "+w.stale+"s</span>":"")+"</td>"+(controls?'<td><button data-w="'+esc(w.name)+'" data-op="'+(s.draining?"undrain":"drain")+'">'+(s.draining?"undrain":"drain")+"</button></td>":"")+"</tr>";
      for(const t of (w.tasks||[]))j+="<tr><td>"+esc(w.name)+"</td><td><code>"+esc(t.id)+"</code></td><td>"+esc(t.state)+"</td><td>"+esc(t.kind+" "+(t.args||[]).join(" "))+"</td><td>"+esc(t.client)+"</td><td>"+age(t.state==="running"?t.started:t.created)+"</td>"+(controls?'<td><button data-w="'+esc(w.name)+'" data-op="cancel" data-id="'+esc(t.id)+'">cancel</button></td>':"")+"</tr>";
    }
    $("workers").innerHTML=h;$("jobs").innerHTML=j;
    {let t=0,fr=0,st=0,out=0,br=0,bw=0,rr=0,rw=0,n=0,low=0,m=0;
      for(const w of f.workers){const g=w.reachable&&w.status&&w.status.storage;if(!g)continue;n++;t+=g.disk_total||0;fr+=g.disk_free||0;st+=g.state_bytes||0;out+=g.task_output_bytes||0;br+=g.io_read_bytes||0;bw+=g.io_write_bytes||0;if(rates[w.name]){m++;rr+=rates[w.name].r;rw+=rates[w.name].w}if(g.disk_total&&g.disk_free/g.disk_total<.2)low++}
      const lowTxt=low?" <span class='warn'>("+low+" below 20% free)</span>":"";
      const ioTxt="<br>fleet disk I/O: "+(m?"read <b>"+sz(rr)+"/s</b>, write <b>"+sz(rw)+"/s</b> now":"measuring")+" <span class='dim'>&middot; since boot read "+sz(br)+", written "+sz(bw)+" &middot; task stores "+sz(st)+", task output "+sz(out)+"</span>";
      $("fstor").innerHTML=n?"fleet storage: <b>"+sz(fr)+" free</b> of "+sz(t)+" across "+n+" workers"+lowTxt+ioTxt:""}
    $("cache").innerHTML=(f.caches||[]).map(c=>c.reachable?"cache "+esc(c.url)+": <b>"+sz(c.curr_size)+"</b> on disk of "+sz(c.max_size)+" max, "+c.num_files+" files, "+sz(c.uncompressed_size)+" uncompressed"+(c.s3?", s3 tier: "+c.s3.hits+" hits / "+c.s3.misses+" misses":""):"cache "+esc(c.url)+': <span class="bad">unreachable</span>').join("<br>");
    $("sum").textContent=up+"/"+f.workers.length+" workers up, "+run+" of "+slots+" job slots busy, "+que+" queued";
    $("age").textContent="updated "+new Date().toLocaleTimeString();
    if(controls)$("tokbox").hidden=false;
  }catch(e){$("age").textContent="error: "+e.message}
}
document.addEventListener("click",e=>{const d=e.target.dataset;if(d&&d.op)act(d.w,d.op,d.id||"")});
$("url").textContent=location.origin+"/";$("tok").value=token;$("tok").onchange=e=>{token=e.target.value;sessionStorage.setItem("fleet-token",token)};
refresh();setInterval(refresh,4000);refreshBuilds();setInterval(refreshBuilds,5000);
</script></body></html>)HTML";


const char kWorkerBody[] = R"HTML(</style></head><body>
<header><h1><a href="/">farm fleet</a> / <span id="name"></span></h1><span id="state" class="pill"></span><small id="ver"></small><small id="age"></small></header>
<main>
<div id="down" class="bad" hidden></div>
<table id="load"><tr><th>cpu</th><th>memory</th><th>disk</th><th>jobs (running / max simultaneous)</th><th>backlog</th><th>back-pressure</th></tr><tr id="loadrow"></tr></table>
<div id="stor" class="dim"></div>
<h3>Running</h3><table id="running"></table>
<h3>Queued</h3><table id="queued"></table>
<h3>Recent</h3><table id="recent"></table>
<h3>Node</h3><pre id="caps" class="dim"></pre>
</main>
<script>
"use strict";
const $=id=>document.getElementById(id);
const name=decodeURIComponent(location.pathname.replace(/^\/worker\//,""));$("name").textContent=name;document.title=name+" - farm fleet";
function sz(n){n=+n||0;const u=["B","KiB","MiB","GiB","TiB"];let i=0;while(n>=1024&&i<4){n/=1024;i++}return (i?n.toFixed(n<10?1:0):n)+" "+u[i]}
const prevIO={},rates={};
function stor(s,key){const g=s.storage;if(!g)return"";key=key||"self";const now=Date.now()/1000;
  if(g.io_read_bytes!==undefined){const p=prevIO[key];if(p&&now>p.t)rates[key]={r:Math.max(0,(g.io_read_bytes-p.r)/(now-p.t)),w:Math.max(0,(g.io_write_bytes-p.w)/(now-p.t))};prevIO[key]={t:now,r:g.io_read_bytes,w:g.io_write_bytes}}
  const f=g.disk_total?g.disk_free/g.disk_total:1,rt=rates[key];
  const io=g.io_read_bytes===undefined?"":"disk I/O "+(rt?"read "+sz(rt.r)+"/s, write "+sz(rt.w)+"/s":"measuring")+"; since boot read "+sz(g.io_read_bytes)+", written "+sz(g.io_write_bytes)+"; ";
  return '<span class="'+(f<.1?"bad":f<.2?"warn":"")+'">'+sz(g.disk_free)+" free</span> of "+sz(g.disk_total)+' <span class="dim">('+io+"task store "+sz(g.state_bytes)+", task output "+sz(g.task_output_bytes)+")</span>"}
function bar(v,peak,tip){v=Math.max(0,Math.min(1,v||0));const c=v>.9?"h":v>.75?"w":"";const pk=peak===undefined?"":'<b style="left:'+Math.round(Math.max(0,Math.min(1,peak||0))*100)+'%"></b>';return '<span class="bar"'+(tip?' title="'+tip+'"':"")+'><i class="'+c+'" style="width:'+Math.round(v*100)+'%"></i>'+pk+'</span>'+Math.round(v*100)+"%"}
function mean(u,k){const m=u&&u.mean_1m;return m&&typeof m[k]==="number"?m[k]:((u&&u[k])||0)}
function peak(u,k){const n=u&&u.now;return n&&typeof n[k]==="number"?n[k]:((u&&u[k])||0)}
function pc(v){return Math.round((v||0)*100)+"%"}
function ubar(u,k){u=u||{};const m=u.mean_5m&&typeof u.mean_5m[k]==="number"?", 5m mean "+pc(u.mean_5m[k]):"";return bar(mean(u,k),peak(u,k),"charted: 1m mean "+pc(mean(u,k))+"; marker: now "+pc(peak(u,k))+m)}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
function age(t){if(!t)return"";const s=Math.max(0,Date.now()/1000-t);return s<90?Math.round(s)+"s":s<5400?Math.round(s/60)+"m":s<172800?(s/3600).toFixed(1)+"h":Math.round(s/86400)+"d"}
function rows(ts,col){
  if(!ts.length)return'<tr><td class="dim">none</td></tr>';
  let h="<tr><th>id</th><th>state</th><th>command</th><th>client</th><th>prio</th><th>labels</th><th>"+col+"</th></tr>";
  for(const t of ts){const lb=Object.entries(t.labels||{}).map(([k,v])=>esc(k+"="+v)).join(" ");
    const when=t.state==="running"?age(t.started):t.state==="queued"?age(t.created):age(t.finished)+" ago";
    const cls=t.state==="succeeded"?"ok":t.state==="failed"?"bad":"dim";
    h+="<tr><td><code>"+esc(t.id)+"</code></td><td class='"+cls+"'>"+esc(t.state)+(t.error?" <span class='dim'>"+esc(t.error)+"</span>":"")+"</td><td>"+esc(t.kind+" "+(t.args||[]).join(" "))+"</td><td>"+esc(t.client)+"</td><td>"+t.priority+"</td><td class='dim'>"+lb+"</td><td>"+when+"</td></tr>"}
  return h;
}
async function refresh(){
  try{
    const r=await fetch("/api/fleet/worker/"+encodeURIComponent(name));const w=await r.json();
    if(r.status===404){$("down").hidden=false;$("down").textContent="no such worker";return}
    if(!w.reachable){$("down").hidden=false;$("down").textContent="unreachable: "+(w.note?w.note+" - ":"")+(w.error||"");$("state").textContent="down";$("state").className="pill bad";return}
    $("down").hidden=true;
    const s=w.status,u=s.utilization||{};
    $("ver").textContent="v"+(w.version||"")+" "+(w.os||"")+" "+(w.arch||"");
    $("state").textContent=s.draining?"draining":"accepting";$("state").className="pill "+(s.draining?"warn":"ok");
    const bp=s.draining?"draining":s.backlog.length>=s.backlog.max?"full (429)":s.accepting==="reject"?"refusing new work (503)":Math.max(mean(u,"cpu"),mean(u,"mem"),mean(u,"io"))>.8?"busy":"accepting";
    $("loadrow").innerHTML="<td>"+ubar(u,"cpu")+"</td><td>"+ubar(u,"mem")+"</td><td>"+ubar(u,"disk")+"</td><td>"+s.running+" / "+s.max_running+"</td><td>"+s.backlog.length+" / "+s.backlog.max+"</td><td>"+bp+"</td>";
    $("stor").innerHTML="storage: "+stor(s,"w");
    const run=(w.tasks||[]).filter(t=>t.state==="running"),que=(w.tasks||[]).filter(t=>t.state==="queued");
    $("running").innerHTML=rows(run,"running");$("queued").innerHTML=rows(que,"waiting");
    const rec=(w.recent||[]).sort((a,b)=>(b.finished||0)-(a.finished||0)).slice(0,30);$("recent").innerHTML=rows(rec,"finished");
    const c=w.capabilities||{};
    $("caps").textContent="node: "+(w.node||"")+"\nkinds: "+(c.kinds||[]).join(", ")+"\nmax per task: "+JSON.stringify(c.limits||{})+"\nrunner: "+(c.runner||"")+"  auth: "+(c.auth||"")+"\nfeatures: "+(c.features||[]).join(", ");
    $("age").textContent="updated "+new Date().toLocaleTimeString();
  }catch(e){$("age").textContent="error: "+e.message}
}
refresh();setInterval(refresh,4000);
</script></body></html>)HTML";

std::string* build(int page) {
  bool fleet = page == 1;
  auto* s = new std::string(kNodeHead);
  *s += kStyle;
  *s += page == 2 ? kWorkerBody : fleet ? kFleetBody : kNodeBody;
  if (fleet) {  // the fleet page shares the node head but has its own title
    size_t i = s->find("<title>farmd</title>");
    s->replace(i, 20, "<title>farm fleet</title>");
  }
  return s;
}

}  // namespace

const char* ui_node_page() { static const std::string* p = build(0); return p->c_str(); }
const char* ui_fleet_page() { static const std::string* p = build(1); return p->c_str(); }
const char* ui_worker_page() { static const std::string* p = build(2); return p->c_str(); }

}  // namespace farmd
