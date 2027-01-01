// SPDX-License-Identifier: BSD-2-Clause
// The farmd-fleet page: one static HTML document with vanilla JS and CSS, no external resource, embedded in the binary. It renders what the service
// pushes on /events (a snapshot of workers, builds and tasks) and fetches /api/worker/NAME for the per-worker history. Every string that came from a
// worker (task arguments, labels, errors) is put into the page with textContent, never as markup.
#include <string>

namespace farmd {

const char* ui_fleet_dag_css();   // fleet_service_dag_ui.cpp
const char* ui_fleet_dag_js();

static const char* kCss = R"CSS(
:root{--bg:#f6f7f9;--fg:#1b1f24;--mut:#667085;--card:#fff;--line:#e3e6ea;--ok:#1a7f4b;--warn:#b7791f;--bad:#c0392b;--acc:#2f6fed;--bar:#e8ebef}
@media(prefers-color-scheme:dark){:root:not([data-theme=light]){--bg:#0f1318;--fg:#e6e9ee;--mut:#8b95a3;--card:#171c23;--line:#262d37;--ok:#3ecf8e;--warn:#e6b450;--bad:#ff6b6b;--acc:#6ea0ff;--bar:#262d37}}
:root[data-theme=dark]{--bg:#0f1318;--fg:#e6e9ee;--mut:#8b95a3;--card:#171c23;--line:#262d37;--ok:#3ecf8e;--warn:#e6b450;--bad:#ff6b6b;--acc:#6ea0ff;--bar:#262d37}
#chips{display:flex;flex-wrap:wrap;gap:4px}a{color:var(--acc)}*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:14px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{display:flex;flex-wrap:wrap;gap:12px;align-items:center;padding:10px 18px;background:var(--card);border-bottom:1px solid var(--line);position:sticky;top:0;z-index:2}
header h1{font-size:16px;margin:0 8px 0 0}nav a{color:var(--mut);text-decoration:none;padding:6px 10px;border-radius:6px}nav a.on{background:var(--bar);color:var(--fg)}
.sp{flex:1}.chip{font-size:12px;padding:2px 8px;border-radius:10px;background:var(--bar);color:var(--mut);white-space:nowrap}
.dot{display:inline-block;width:8px;height:8px;border-radius:50%;background:var(--mut);margin-right:5px}.dot.live{background:var(--ok)}.dot.bad{background:var(--bad)}
button,select,input{font:inherit;color:var(--fg);background:var(--card);border:1px solid var(--line);border-radius:6px;padding:4px 8px}button{cursor:pointer}
main{padding:16px 18px;max-width:1500px;margin:0 auto}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(300px,1fr));gap:12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px 14px}.card.stale{opacity:.6}.card.down{border-color:var(--bad)}
.card h3{margin:0 0 2px;font-size:15px}.card h3 a{color:var(--fg);text-decoration:none}.card h3 a:hover{color:var(--acc)}
.row{display:flex;gap:8px;align-items:center;justify-content:space-between}.mut{color:var(--mut);font-size:12px}
.out{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:8px;max-height:45vh;overflow:auto;font-size:12px;white-space:pre-wrap}.filters button.on{border-color:var(--acc)}.now{margin-top:8px;border-top:1px solid var(--line);padding-top:6px;display:flex;flex-direction:column;gap:3px}.nowrow{display:flex;gap:8px;align-items:baseline;font-size:12px}.nowrow a{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--fg);text-decoration:none}.nowrow a:hover{color:var(--acc)}
.badge{font-size:11px;padding:1px 7px;border-radius:9px;border:1px solid var(--line);color:var(--mut)}
.badge.live,.badge.accepting{color:var(--ok);border-color:var(--ok)}.badge.stale,.badge.busy,.badge.draining,.badge.connecting,.badge.polling{color:var(--warn);border-color:var(--warn)}
.badge.unreachable,.badge.overloaded,.badge.full,.badge.failed{color:var(--bad);border-color:var(--bad)}
.bars{margin:8px 0}.bl{display:grid;grid-template-columns:34px 1fr 40px;gap:6px;align-items:center;font-size:12px;margin:3px 0}
.bar{position:relative;height:8px;background:var(--bar);border-radius:4px;overflow:hidden}.bar i{position:absolute;left:0;top:0;bottom:0;background:var(--acc);border-radius:4px}
.bar i.hi{background:var(--warn)}.bar b{position:absolute;top:0;bottom:0;width:2px;background:var(--fg);opacity:.7}
svg.spark{width:100%;height:36px}svg.spark polyline{fill:none;stroke:var(--acc);stroke-width:1.5}
table{width:100%;border-collapse:collapse;background:var(--card);border:1px solid var(--line);border-radius:10px;overflow:hidden}
th,td{text-align:left;padding:6px 10px;border-bottom:1px solid var(--line);vertical-align:top}th{font-size:12px;color:var(--mut);font-weight:600}
td.args{font-family:ui-monospace,Menlo,monospace;font-size:12px;max-width:520px;overflow-wrap:anywhere}tr:last-child td{border-bottom:0}
.filters{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:12px}.scroll{overflow-x:auto}
.prog{height:10px;background:var(--bar);border-radius:5px;overflow:hidden;display:flex;margin:4px 0}.prog i{display:block;height:100%}.prog .d{background:var(--ok)}.prog .r{background:var(--acc)}.prog .f{background:var(--bad)}
h2{font-size:15px;margin:18px 0 8px}.note{padding:10px 14px;border:1px dashed var(--line);border-radius:10px;color:var(--mut)}
@media(max-width:600px){header{padding:8px 10px}main{padding:10px}}
)CSS";

static const char* kJs = R"JS(
"use strict";
var S={fleet:null,builds:null,tasks:null,hist:{},conn:"connecting",filters:{state:"",worker:"",kind:"",q:""},worker:null},TOKEN=null;
function h(t,a,k){var e=document.createElement(t);if(a)for(var x in a){if(x==="class")e.className=a[x];else if(x==="text")e.textContent=a[x];else if(x.slice(0,2)==="on")e.addEventListener(x.slice(2),a[x]);else e.setAttribute(x,a[x]);}
 (k||[]).forEach(function(c){if(c==null)return;e.appendChild(typeof c==="string"?document.createTextNode(c):c);});return e;}
function $(id){return document.getElementById(id);}
function pct(v){return Math.max(0,Math.min(100,Math.round((v||0)*100)));}
function ago(s){s=Math.round(s);if(s<90)return s+"s";if(s<5400)return Math.round(s/60)+"m";if(s<172800)return Math.round(s/3600)+"h";return Math.round(s/86400)+"d";}
function dur(s){if(!s||s<=0)return "";s=Math.round(s);if(s<60)return s+"s";if(s<3600)return Math.floor(s/60)+"m"+(s%60)+"s";return Math.floor(s/3600)+"h"+Math.floor(s%3600/60)+"m";}
function mean(u,k){u=u||{};var m=u.mean_1m;return m&&typeof m[k]==="number"?m[k]:(typeof u[k]==="number"?u[k]:0);}
function peak(u,k){u=u||{};var n=u.now;return n&&typeof n[k]==="number"?n[k]:(typeof u[k]==="number"?u[k]:0);}
function badge(t,c){return h("span",{class:"badge "+(c||t),text:t});}
function bar(label,m,p){var hi=m>0.8;return h("div",{class:"bl",title:"1 min mean "+pct(m)+"%, now "+pct(p)+"%"},[h("span",{class:"mut",text:label}),h("div",{class:"bar"},[h("i",{class:hi?"hi":"",style:"width:"+pct(m)+"%"}),h("b",{style:"left:"+pct(p)+"%"})]),h("span",{class:"mut",text:pct(m)+"%"})]);}
function spark(vals){var w=200,hh=36,ns="http://www.w3.org/2000/svg",svg=document.createElementNS(ns,"svg");svg.setAttribute("class","spark");svg.setAttribute("viewBox","0 0 "+w+" "+hh);svg.setAttribute("preserveAspectRatio","none");
 if(vals.length<2)return svg;var n=vals.length,pts=[];
 for(var i=0;i<n;i++)pts.push((i*(w/(n-1))).toFixed(1)+","+(hh-2-Math.min(1,Math.max(0,vals[i]))*(hh-4)).toFixed(1));
 var pl=document.createElementNS(ns,"polyline");pl.setAttribute("points",pts.join(" "));svg.appendChild(pl);return svg;}
function healthText(w){if(w.health==="stale")return "stale "+ago(w.stale||0);if(w.health==="unreachable")return "unreachable"+(w.last_seen_ago!=null?" ("+ago(w.last_seen_ago)+")":"");return w.health;}
function pushHist(){(S.fleet.workers||[]).forEach(function(w){var a=S.hist[w.name]||(S.hist[w.name]=[]);if(w.health==="live"||w.health==="polling"){a.push(mean((w.status||{}).utilization,"cpu"));if(a.length>90)a.shift();}});}
function taskSummary(t){var L=t.labels||{},a=(t.args||[]).join(" "),m=a.match(/\/\/[A-Za-z0-9_\/.+-]+:[A-Za-z0-9_.+-]+/g);
 var lab=L.build||L.label||"";if(m&&m.length)return (lab?lab+": ":"")+m[0]+(m.length>1?" +"+(m.length-1):"");
 if(lab)return lab+" "+t.kind;return t.kind+" "+a.slice(0,60);}
function workerCard(w){var st=w.status||{},u=st.utilization||{},bl=st.backlog||{},down=w.health==="unreachable";
 var c=h("div",{class:"card"+(w.health==="stale"?" stale":"")+(down?" down":"")});
 c.appendChild(h("div",{class:"row"},[h("h3",{},[h("a",{href:"#/worker/"+encodeURIComponent(w.name),text:w.name})]),badge(healthText(w),w.health)]));
 c.appendChild(h("div",{class:"mut",text:[w.abi||w.arch,w.os,w.version?"v"+w.version:"",w.source==="mesh"?"mesh member":"",w.via==="events"?"event stream":"polling"].filter(Boolean).join(" · ")}));
 if(w.note)c.appendChild(h("div",{class:"mut",text:w.note}));
 if(!down&&w.health!=="connecting"){
  c.appendChild(h("div",{class:"bars"},[bar("cpu",mean(u,"cpu"),peak(u,"cpu")),bar("mem",mean(u,"mem"),peak(u,"mem")),bar("i/o",mean(u,"io"),peak(u,"io"))]));
  c.appendChild(spark(S.hist[w.name]||[]));
  c.appendChild(h("div",{class:"row"},[h("span",{text:"running "+(st.running||0)+"/"+(st.max_running||0)}),h("span",{text:"queue "+(bl.length||0)+"/"+(bl.max||0)}),badge(w.admission||w.state)]));
  var act_=(((S.tasks||{}).tasks)||[]).filter(function(t){return t.node===w.name&&(t.state==="running"||t.state==="queued");});
  act_.sort(function(a,b){return (a.state==="running"?0:1)-(b.state==="running"?0:1)||(b.duration||0)-(a.duration||0);});
  var box=h("div",{class:"now"});
  if(!act_.length)box.appendChild(h("div",{class:"mut",text:"idle: no running or queued tasks"}));
  act_.slice(0,4).forEach(function(t){box.appendChild(h("div",{class:"nowrow"},[h("span",{class:"mut",text:t.state==="queued"?"queued":"running"}),h("a",{href:"#/tasks",title:(t.args||[]).join(" "),text:taskSummary(t)}),h("span",{class:"mut",text:dur(t.state==="queued"?(t.queued_for||0):(t.duration||0))})]));});
  if(act_.length>4)box.appendChild(h("div",{class:"mut",text:"+"+(act_.length-4)+" more"}));
  c.appendChild(box);
 }else if(w.error)c.appendChild(h("div",{class:"mut",text:w.error}));
 return c;}
function renderWorkers(root){var f=S.fleet;if(!f)return root.appendChild(h("div",{class:"note",text:"waiting for the first snapshot..."}));
 var g=h("div",{class:"grid"});(f.workers||[]).forEach(function(w){g.appendChild(workerCard(w));});
 if(!(f.workers||[]).length)g.appendChild(h("div",{class:"note",text:"the registry lists no nodes"}));root.appendChild(g);
 var ab=activeBuilds();if(ab.length){root.appendChild(h("h2",{text:"Running builds"}));var bg=h("div",{class:"grid"});ab.forEach(function(b){bg.appendChild(buildCard(b));});root.appendChild(bg);}}
function activeBuilds(){return ((S.builds||{}).builds||[]).filter(function(b){return b.state==="running";});}
function taskRow(t,showNode){var tr=h("tr");
 tr.appendChild(h("td",{},[badge(t.state,t.state==="failed"?"failed":t.state==="running"?"live":t.state==="succeeded"?"accepting":"stale")]));
 if(showNode)tr.appendChild(h("td",{},[h("a",{href:"#/worker/"+encodeURIComponent(t.node),text:t.node})]));
 tr.appendChild(h("td",{text:t.kind}));
 var lb=Object.keys(t.labels||{}).map(function(k){return k+"="+t.labels[k];}).join(" ");
 tr.appendChild(h("td",{class:"args"},[h("div",{text:(t.args||[]).join(" ")||"(arguments not fetched)"}),lb?h("div",{class:"mut",text:lb}):null,t.error?h("div",{class:"mut",text:t.error}):null]));
 tr.appendChild(h("td",{text:dur(t.duration)+(t.state==="queued"&&t.queued_for?" waiting "+dur(t.queued_for):"")}));
 tr.appendChild(h("td",{class:"mut",text:t.id}));
 if(S.fleet&&S.fleet.controls){var ended=t.state!=="running"&&t.state!=="queued";tr.appendChild(h("td",{},[h("button",{text:"log",onclick:function(){openLog(t.node,t.id);}})," ",h("button",{text:ended?"delete":"cancel",onclick:function(){if(ended&&!window.confirm("Delete this task and its log?"))return;act({worker:t.node,op:ended?"rm":"cancel",id:t.id});}})]));}
 return tr;}
function taskTable(list,showNode){var th=["state"].concat(showNode?["worker"]:[],["kind","arguments / labels","time","id"]);
 var t=h("table",{},[h("thead",{},[h("tr",{},th.map(function(x){return h("th",{text:x});}))]),h("tbody")]);var b=t.lastChild;
 list.forEach(function(x){b.appendChild(taskRow(x,showNode));});if(!list.length)b.appendChild(h("tr",{},[h("td",{colspan:6,class:"mut",text:"no tasks"})]));
 return h("div",{class:"scroll"},[t]);}
function renderTasks(root){var keep=$("tl")&&$("tf");var T=((S.tasks||{}).tasks)||[],F=S.filters;
 var ws=((S.fleet||{}).workers||[]).map(function(w){return w.name;}),kinds={};T.forEach(function(t){kinds[t.kind]=1;});
 function sel(key,opts,lab){var s=h("select",{onchange:function(){F[key]=this.value;render();}},[h("option",{value:"",text:lab})].concat(opts.map(function(o){return h("option",{value:o,text:o});})));s.value=F[key];return s;}
 var q=h("input",{type:"search",placeholder:"search id, args, labels",value:F.q,oninput:function(){F.q=this.value;clearTimeout(S.qt);S.qt=setTimeout(render,250);}});
 var bar_=h("div",{class:"filters",id:"tf"},[sel("state",["active","queued","running","succeeded","failed","cancelled","ended"],"any state"),sel("worker",ws,"any worker"),sel("kind",Object.keys(kinds).sort(),"any kind"),q]);
 var lst=keep?$("tl"):h("div",{id:"tl"});
 if(!keep){root.appendChild(bar_);root.appendChild(lst);}lst.textContent="";
 var L=T.filter(function(t){if(F.state==="active"&&(t.state!=="queued"&&t.state!=="running"))return false;if(F.state&&F.state!=="active"&&t.state!==F.state)return false;if(F.worker&&t.node!==F.worker)return false;if(F.kind&&t.kind!==F.kind)return false;
  if(F.q){var hay=(t.id+" "+t.kind+" "+(t.args||[]).join(" ")+" "+Object.keys(t.labels||{}).map(function(k){return k+"="+t.labels[k];}).join(" ")+" "+(t.error||"")).toLowerCase();if(hay.indexOf(F.q.toLowerCase())<0)return false;}return true;});
 lst.appendChild(h("div",{class:"mut",text:L.length+" of "+(((S.tasks||{}).total)||T.length)+" tasks (newest "+T.length+" shown)"}));lst.appendChild(taskTable(L,true));}
function buildCard(b){var c=h("div",{class:"card"});var tk=b.tasks||{};
 c.appendChild(h("div",{class:"row"},[h("h3",{},[h("a",{href:"#/build/"+encodeURIComponent(b.name),text:b.title||b.name})]),badge(b.state,b.state==="running"?"live":b.state==="failed"?"failed":b.state==="done"?"accepting":"stale")]));
 c.appendChild(h("div",{class:"mut",text:b.name+(b.started?" · started "+ago(Date.now()/1000-b.started)+" ago":"")+(tk.tasks?" · tasks: "+(tk.running||0)+" running, "+(tk.queued||0)+" queued, "+(tk.succeeded||0)+" done, "+(tk.failed||0)+" failed":"")}));
 Object.keys(b.abis||{}).sort().forEach(function(abi){var a=b.abis[abi],tot=a.total||0,done=a.done||0,fl=a.failed_count!=null?a.failed_count:(a.failed||0),run=a.running||0;
  c.appendChild(h("div",{class:"row"},[h("span",{text:abi}),h("span",{class:"mut",text:done+"/"+tot+(run?" ("+run+" running)":"")+(fl?", "+fl+" failed":"")})]));
  var d=tot?Math.round(100*done/tot):0,f=tot?Math.round(100*fl/tot):0,r=tot?Math.round(100*run/tot):0;
  c.appendChild(h("div",{class:"prog"},[h("i",{class:"d",style:"width:"+d+"%"}),h("i",{class:"r",style:"width:"+r+"%"}),h("i",{class:"f",style:"width:"+f+"%"})]));});
 var fr=b.failed_roots||[];if(fr.length){c.appendChild(h("div",{class:"mut",text:"failed roots ("+fr.length+")"}));fr.slice(0,8).forEach(function(x){c.appendChild(h("div",{class:"args mut",text:(x.abi?x.abi+": ":"")+x.root+(x.error?" - "+x.error:"")}));});}
 return c;}
function renderBuilds(root){var B=((S.builds||{}).builds)||[];if(!B.length){root.appendChild(h("div",{class:"note",text:"No builds. A build appears when tasks carry the label build=NAME, or when a driver publishes progress to POST /v1/builds/NAME."}));return;}
 [["Releases",function(b){return b.kind!=="component";}],["Component builds",function(b){return b.kind==="component";}]].forEach(function(s){var L=B.filter(s[1]);root.appendChild(h("h2",{text:s[0]}));if(!L.length){root.appendChild(h("div",{class:"note",text:"none"}));return;}var g=h("div",{class:"grid"});L.forEach(function(b){g.appendChild(buildCard(b));});root.appendChild(g);});}
function renderBuild(root,name){var b=((S.builds||{}).builds||[]).filter(function(x){return x.name===name;})[0];root.appendChild(h("p",{},[h("a",{href:"#/builds",text:"< builds"})]));
 if(!b){root.appendChild(h("div",{class:"note",text:"no such build"}));return;}root.appendChild(buildCard(b));root.appendChild(h("p",{},[h("button",{text:"what is left, as a graph",onclick:function(){showGraph("",name);}})]));
 root.appendChild(h("h2",{text:"Tasks"}));var L=(((S.tasks||{}).tasks)||[]).filter(function(t){return (t.labels||{}).build===name;});root.appendChild(taskTable(L,true));}
function span(a){if(a.length<2)return "few seconds";return dur(a[a.length-1].t-a[0].t);}
function lineChart(samples){var w=800,hh=140,ns="http://www.w3.org/2000/svg",svg=document.createElementNS(ns,"svg");svg.setAttribute("viewBox","0 0 "+w+" "+hh);svg.setAttribute("class","spark");svg.style.height="140px";
 [["cpu","var(--acc)"],["mem","var(--warn)"],["io","var(--ok)"]].forEach(function(k){if(samples.length<2)return;var pts=samples.map(function(s,i){return (i*w/(samples.length-1)).toFixed(1)+","+(hh-4-Math.min(1,s[k[0]]||0)*(hh-8)).toFixed(1);});
  var pl=document.createElementNS(ns,"polyline");pl.setAttribute("points",pts.join(" "));pl.setAttribute("style","fill:none;stroke:"+k[1]+";stroke-width:2");svg.appendChild(pl);});return svg;}
function renderWorker(root,name){root.appendChild(h("p",{},[h("a",{href:"#/",text:"< fleet"})]));var w=S.worker&&S.worker.name===name?S.worker:null;
 if(!w){root.appendChild(h("div",{class:"note",text:"loading "+name+"..."}));return;}
 root.appendChild(workerCard(w));
 root.appendChild(h("h2",{text:"Load, last "+span(w.samples||[])+" (cpu blue, mem amber, i/o green)"}));root.appendChild(h("div",{class:"card"},[lineChart(w.samples||[])]));
 var st=w.stream||{};root.appendChild(h("div",{class:"mut",text:"stream: "+st.events+" events, "+st.reconnects+" reconnects, "+st.resyncs+" restarts seen, "+st.gaps+" gaps, "+st.snapshots+" snapshots; seq "+st.seq}));
 if(S.fleet&&S.fleet.controls){root.appendChild(h("p",{},[h("button",{text:"drain",onclick:function(){act({worker:name,op:"drain"});}})," ",h("button",{text:"undrain",onclick:function(){act({worker:name,op:"undrain"});}})]));}
 root.appendChild(h("h2",{text:"Tasks"}));root.appendChild(taskTable(w.tasks||[],false));}
// The controls token is asked for once and kept for this tab only.
function token(){if(!TOKEN){try{TOKEN=sessionStorage.getItem("token");}catch(x){}}if(!TOKEN){TOKEN=window.prompt("controls token");try{if(TOKEN)sessionStorage.setItem("token",TOKEN);}catch(x){}}return TOKEN;}
function forget(){TOKEN=null;try{sessionStorage.removeItem("token");}catch(x){}}
function authFetch(u,o){var t=token();if(!t)return Promise.reject(new Error("no token"));o=o||{};o.headers=o.headers||{};o.headers["Authorization"]="Bearer "+t;return fetch(u,o).then(function(r){if(r.status===401){forget();alert("that token was refused");throw new Error("refused");}return r;});}
function post(u,b){return authFetch(u,{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(b)}).then(function(r){return r.json();}).then(function(j){if(!j.ok)alert(j.error||"refused");return j;});}
// A download: the browser cannot send the token, so the service gives a one-use address for exactly this file.
function download(path,query){post("/api/ticket",{path:path,query:query||{}}).then(function(j){if(j.ok){var a=h("a",{href:j.url,download:""});document.body.appendChild(a);a.click();a.remove();}}).catch(function(){});}
function act(b){post("/api/action",b).catch(function(){});}
// Components: browse what can be built (farmctl list), build it on the farm (farmctl build --farm --json) and watch its steps.
var C={q:"",base:"",f:{},off:0,sel:{},list:null,review:null,builds:[],id:null,build:null,amd64:true,aarch64:true,verbose:false,busy:false};
function get(u){return fetch(u).then(function(r){return r.json();});}
function age(s){if(s==null)return "";return s<60?s+"s":s<3600?Math.floor(s/60)+"m"+("0"+s%60).slice(-2)+"s":Math.floor(s/3600)+"h"+("0"+Math.floor(s%3600/60)).slice(-2)+"m";}
function stepLine(e){if(e.event==="output")return (e.worker?e.worker+": ":"")+(e.label?e.label+"| ":"")+e.line;
 var pre=e.abi?e.abi+" ":"";if(e.event==="running")return pre+"---- "+e.done+"/"+(e.total||"?")+" done; running: "+(e.running||[]).map(function(r){return r.label+" "+r.step+" "+age(r.elapsed_s)+" ("+r.worker+")";}).join(", ");
 var what=e.event==="step"?e.step:e.event==="failed"?"FAILED":e.event;var extra=[e.worker,e.elapsed_s!=null?age(e.elapsed_s):""].filter(Boolean).join(", ");
 return pre+"===> ["+e.done+"/"+(e.total||"?")+"] "+e.label+": "+what+(extra?" ("+extra+")":"");}
// The selection is one expression of the predicate language: what was typed, narrowed by the filters. `farmctl list` takes the same text.
function composed(){var parts=[];["category","kind","manifest","state"].forEach(function(k){if(C.f[k])parts.push(C.f[k]);});if(!parts.length)return C.base;if(C.base)parts.unshift("("+C.base+")");return parts.join(" and ");}
function setQuery(){C.q=composed();var box=$("compq");if(box)box.value=C.q;C.off=0;C.review=null;drawReview();loadList();}
function search(all){if(all){C.base="";C.f={};}C.q=composed();var box=$("compq");if(box)box.value=C.q;C.off=0;C.review=null;drawReview();loadList();}
function shellQuote(s){return "'"+s.split("'").join("'\\''")+"'";}
function loadList(){clearTimeout(C.timer);C.busy=!C.list;var seq=C.seq=(C.seq||0)+1;drawComponents();
 get("/api/components?q="+encodeURIComponent(C.q)+"&offset="+C.off+"&limit=200").then(function(j){if(seq!==C.seq)return;C.list=j;C.busy=false;drawComponents();
  if(j.pending)C.timer=setTimeout(function(){if(route()==="/components")loadList();else C.list=null;},3000);}).catch(function(){if(seq!==C.seq)return;C.busy=false;C.list={ok:false,error:"the service did not answer"};drawComponents();});}
function abisChosen(){return [C.amd64?"amd64":"",C.aarch64?"aarch64":""].filter(Boolean);}
// Nothing is built or downloaded without being shown first: how many components, and the graph of them and what they depend on.
function review(kind,labels,query,count){var abis=abisChosen();if(!abis.length){alert("choose an architecture");return;}
 if(kind==="package"&&abis.length!==1){alert("a package is of one architecture: tick only amd64 or only aarch64");return;}
 if(!count){alert("choose at least one component");return;}C.review={kind:kind,labels:labels,query:query,count:count,abis:abis.join(",")};
 if(route()!=="/components")location.hash="#/components";else drawReview();}
function drawReview(){var box=$("compreview");if(!box)return;box.textContent="";var R=C.review;if(!R)return;
 var what=(R.kind==="package"?"Build and download ":"Build ")+R.count+" component"+(R.count===1?"":"s")+" for "+R.abis;
 var card=h("div",{class:"card"},[h("h3",{text:what}),h("div",{class:"mut",text:R.labels?R.labels.slice(0,8).join(" ")+(R.labels.length>8?" ...":""):R.query||"every component"}),
  h("div",{class:"filters"},[h("button",{id:"rgo",text:"confirm: "+what,onclick:submitBuild}),h("button",{text:"cancel",onclick:function(){C.review=null;drawReview();}})])]);
 box.appendChild(card);var q=R.labels?R.labels.join(" "):R.query;
 if(R.labels&&R.labels.length>90){card.appendChild(h("div",{class:"note",text:"no preview of this many ticked components: select them with an expression to see their graph"}));return;}
 var gbox=h("div");card.appendChild(gbox);dagView(gbox,{url:function(focus){return "/api/dag?source=components&focus="+encodeURIComponent(focus)+"&q="+encodeURIComponent(q);}}).reload(false);
 box.scrollIntoView();}
function submitBuild(){var R=C.review;if(!R)return;var b={kind:R.kind,abis:R.abis,verbose:C.verbose,confirm:R.count};if(R.labels)b.labels=R.labels;else b.query=R.query||"*";
 authFetch("/api/build",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(b)}).then(function(r){return r.json();}).then(function(j){
  if(j.needs_confirm){R.count=j.needs_confirm;drawReview();alert("the selection is now "+j.needs_confirm+" components: look and confirm again");return;}
  if(!j.ok){alert(j.error||"refused");return;}C.id=j.id;C.build=null;C.sel={};C.review=null;drawReview();pollComponents();drawComponents();}).catch(function(){});}
function startBuild(){var labels=Object.keys(C.sel);review("components",labels,"",labels.length);}
function startPackage(label){review("package",[label],"",1);}
function startRelease(kind){var abis=abisChosen().join(",");if(!abis){alert("choose an architecture");return;}
 if(!window.confirm("Start a "+kind+" build of the checkout's current commit for "+abis+"? It uses the whole farm for hours."))return;submitBuild({kind:kind,abis:abis,verbose:C.verbose});}
function pollComponents(){if(route()!=="/components")return;get("/api/uibuilds").then(function(j){C.builds=j.builds||[];if(!C.id&&C.builds.length)C.id=C.builds[0].id;if(!C.id){drawBuilds();return;}
 var id=C.id,u="/api/uibuilds/"+encodeURIComponent(id);
 (C.verbose&&TOKEN?authFetch(u+"?full=1").then(function(r){return r.json();}):get(u).then(function(b){return TOKEN?authFetch(u+"?full=1").then(function(r){return r.json();}).then(function(f){b.log_tail=f.log_tail;return b;}):b;}))
  .then(function(b){if(id!==C.id)return;C.build=b;drawBuilds();}).catch(function(){});}).catch(function(){});}
function check(label,key){var c=h("input",{type:"checkbox"});c.checked=!!C[key];c.addEventListener("change",function(){C[key]=c.checked;pollComponents();});return h("label",{},[c,h("span",{text:" "+label})]);}
function drawComponents(){var box=$("complist");if(!box)return;box.textContent="";if(C.busy){box.appendChild(h("div",{class:"note",text:"listing..."}));return;}var L=C.list;
 if(!L)return;
 if(!L.ok){box.appendChild(h("div",{class:"note",text:L.pending?L.error+" ("+L.waited_s+"s so far; a first listing takes a minute or two)...":L.error}));return;}
 var controls=S.fleet&&S.fleet.controls;
 var from=L.count?L.offset+1:0,to=L.offset+L.shown;
 function page(text,off,on){var b=h("button",{text:text,onclick:function(){C.off=off;loadList();}});if(!on)b.disabled=true;return b;}
 box.appendChild(h("div",{class:"filters"},[page("< previous",Math.max(0,L.offset-200),L.offset>0),page("next >",to,to<L.count),
  h("span",{class:"mut",text:"showing "+from+"\u2013"+to+" of "+L.count+(L.count<L.total?" matching, of "+L.total+" components":" components")+(L.refreshing?" (reading a newer list)":"")})]));
 (L.notes||[]).forEach(function(n){box.appendChild(h("div",{class:"mut",text:"built evidence, "+n}));});
 var cmd=h("input",{type:"text",id:"compcmd",readonly:"readonly",size:"70",value:"farmctl list "+(C.q?shellQuote(C.q):"--all")});
 var acts=h("div",{class:"filters"},[cmd,h("button",{text:"copy",onclick:function(){cmd.select();document.execCommand("copy");}}),h("button",{text:"preview graph",onclick:function(){showGraph(C.q);}})]);
 if(controls){acts.appendChild(h("button",{id:"buildsel",text:"build "+L.count+" matching...",onclick:function(){review("components",null,C.q,L.count);}}));
  acts.appendChild(h("button",{text:"download "+L.count+" matching...",onclick:function(){review("package",null,C.q,L.count);}}));}
 box.appendChild(acts);fillFilters(L);
 var tb=h("tbody");(L.components||[]).forEach(function(c){var cb=h("input",{type:"checkbox"});cb.checked=!!C.sel[c.label];cb.addEventListener("change",function(){if(cb.checked)C.sel[c.label]=1;else delete C.sel[c.label];});
  tb.appendChild(h("tr",{},[h("td",{},[cb]),h("td",{text:c.label}),h("td",{class:"mut",text:c.kind}),h("td",{},[h("button",{text:"dependencies",onclick:function(){showGraph(c.label);}})," ",controls?h("button",{text:"download",onclick:function(){startPackage(c.label);}}):null])]));});
 box.appendChild(h("div",{class:"scroll"},[h("table",{},[tb])]));}
function fillFilters(L){function fill(key,id,label,items){var s=$(id);if(!s)return;var now=C.f[key]||"";s.textContent="";s.appendChild(h("option",{value:"",text:label+": any"}));
  var seen=false;items.forEach(function(x){seen=seen||x[0]===now;s.appendChild(h("option",{value:x[0],text:x[1]}));});if(now&&!seen)s.appendChild(h("option",{value:now,text:now}));s.value=now;}
 fill("category","fcat","category",(L.categories||[]).map(function(c){return [c.id.indexOf("pkgs/")===0?"path("+c.id+"/*)":"(path("+c.id+") or path("+c.id+"/*))",c.id+" ("+c.count+")"];}));
 fill("kind","fkind","kind",(L.kinds||[]).map(function(c){return ["kind("+c.id+")",c.id+" ("+c.count+")"];}));
 fill("manifest","fman","manifest",[["manifest(base)","base"],["manifest(desktop)","desktop"]]);
 var st=[];["amd64","aarch64"].forEach(function(a){st.push(["built("+a+")","built, "+a],["not built("+a+")","not built, "+a],["packaged("+a+")","packaged, "+a]);});fill("state","fstate","state",st);}
function drawBuilds(){var box=$("compbuilds");if(!box)return;var pre=$("compout"),stick=!pre||pre.scrollTop+pre.clientHeight>=pre.scrollHeight-4,top=pre?pre.scrollTop:0;box.textContent="";
 if(!C.builds.length){box.appendChild(h("div",{class:"note",text:"no builds started from this page"}));return;}
 var bar=h("div",{class:"filters"});C.builds.slice(0,10).forEach(function(b){var what=(b.labels||[]).length?b.labels[0]+(b.labels.length>1?" +"+(b.labels.length-1):""):b.kind;
  bar.appendChild(h("button",{text:b.state+" "+(b.kind==="package"?"package ":"")+what+" "+(b.abis||""),class:b.id===C.id?"on":"",onclick:function(){C.id=b.id;C.build=null;pollComponents();}}));});box.appendChild(bar);
 var B=C.build;if(!B||!B.ok)return;var controls=S.fleet&&S.fleet.controls,acts=h("div",{class:"filters"});
 if(controls){acts.appendChild(h("button",{text:"save full log",onclick:function(){download("/api/uibuilds/"+B.id+"/log");}}));
  if(B.state==="running")acts.appendChild(h("button",{text:"cancel",onclick:function(){if(window.confirm("Cancel this build?"))post("/api/cancelbuild",{id:B.id});}}));
  if(B.package)acts.appendChild(h("button",{text:"download "+B.package,onclick:function(){download("/api/uibuilds/"+B.id+"/package");}}));}
 box.appendChild(acts);
 var release=B.kind==="release"||B.kind==="world"||B.kind==="ports";
 var text=release?(B.log_tail||"enter the token (save full log) to see the messages; the progress is on the Graph and Builds pages"):(B.events||[]).map(stepLine).join("\n")||(B.state==="running"?"starting...":"no steps were recorded");
 pre=h("pre",{id:"compout",class:"out",text:text});box.appendChild(pre);
 if(!release&&(B.state==="failed"||B.state==="lost")&&B.log_tail)box.appendChild(h("pre",{class:"out",text:B.log_tail}));pre.scrollTop=stick?pre.scrollHeight:top;}
function renderComponents(root){var q=h("input",{type:"search",id:"compq",size:"60",placeholder:"name or glob, or e.g. manifest(desktop) and not built(amd64)",value:C.q});q.addEventListener("input",function(){C.base=q.value;C.f={};C.q=q.value;});q.addEventListener("keydown",function(e){if(e.key==="Enter")search(false);});
 var controls=S.fleet&&S.fleet.controls;
 root.appendChild(h("div",{class:"filters",id:"compf"},[q,h("button",{text:"Search",onclick:function(){search(false);}}),h("button",{text:"Show all",onclick:function(){search(true);}}),check("amd64","amd64"),check("aarch64","aarch64"),check("full output","verbose"),
  controls?h("button",{text:"Build on the farm",onclick:startBuild,title:"the ticked components"}):h("span",{class:"mut",text:"read-only: building, logs and downloads need --controls"})]));
 if(controls)root.appendChild(h("div",{class:"filters"},[h("span",{class:"mut",text:"whole system:"}),h("button",{text:"build world",onclick:function(){startRelease("world");}}),h("button",{text:"build ports",onclick:function(){startRelease("ports");}}),h("button",{text:"build release",onclick:function(){startRelease("release");}})]));
 var fr=h("div",{class:"filters"},[h("span",{class:"mut",text:"filter:"})]);[["category","fcat"],["kind","fkind"],["manifest","fman"],["state","fstate"]].forEach(function(x){
  var s=h("select",{id:x[1],onchange:function(){C.f[x[0]]=this.value;setQuery();}},[h("option",{value:"",text:x[0]+": any"})]);fr.appendChild(s);});root.appendChild(fr);
 root.appendChild(h("div",{id:"compreview"}));drawReview();
 root.appendChild(h("h2",{text:"Builds started here"}));root.appendChild(h("div",{id:"compbuilds"}));root.appendChild(h("h2",{text:"Components"}));root.appendChild(h("div",{id:"complist"}));drawBuilds();if(C.list&&C.list.ok)drawComponents();else{C.list=null;loadList();}}
// The Graph page: the dependencies of a pattern, or what a release has still to build.
var G={source:"components",q:"",run:"",abi:"",built:false,runs:[],view:null};
function showGraph(q,run){G.q=q||"";G.source=run?"run":"components";G.run=run||"";G.view=null;if(location.hash==="#/graph"){$("view").textContent="";render();}else location.hash="#/graph";}
function graphURL(focus){var u="/api/dag?source="+G.source+"&focus="+encodeURIComponent(focus);return G.source==="run"?u+"&run="+encodeURIComponent(G.run)+"&abi="+encodeURIComponent(G.abi)+(G.built?"&built=1":""):u+"&q="+encodeURIComponent(G.q);}
function graphPanel(n,V){var box=h("div"),controls=S.fleet&&S.fleet.controls,leaf=n.leaf&&!n.external;
 box.appendChild(h("div",{class:"mut",text:n.count+" node(s) "+DAG_STATES.filter(function(s){return n.states[s];}).map(function(s){return s+" "+n.states[s];}).join(", ")}));
 var acts=h("div",{class:"filters"});
 if(n.external||n.folder)acts.appendChild(h("button",{text:"open",onclick:function(){V.open(n.id.replace(/^outside /,""));}}));
 if(leaf&&G.source==="components"){acts.appendChild(h("button",{text:"only its dependencies",onclick:function(){showGraph(n.id);}}));
  if(controls){acts.appendChild(h("button",{text:"build "+abisChosen().join("+")+"...",onclick:function(){review("components",[n.id],"",1);}}));acts.appendChild(h("button",{text:"download package",onclick:function(){startPackage(n.id);}}));}}
 if(leaf&&G.source==="run"){var ts=(((S.tasks||{}).tasks)||[]).filter(function(t){return (t.labels||{}).build===G.run&&(t.args||[]).join(" ").split(/[\s;]+/).indexOf(n.id)>=0;});
  ts.slice(0,3).forEach(function(t){acts.appendChild(h("button",{text:"log: "+t.node+" ("+t.state+")",onclick:function(){openLog(t.node,t.id);}}));});
  if(!ts.length)box.appendChild(h("div",{class:"mut",text:"no task of this run is building it now"}));}
 box.appendChild(acts);return box;}
function renderGraph(root){var src=h("select",{id:"gsrc",onchange:function(){var v=this.value;G.source=v===""?"components":"run";G.run=v;G.view=null;root.textContent="";renderGraph(root);}},[h("option",{value:"",text:"components: dependencies"})]);
 var bar_=h("div",{class:"filters",id:"graphf"},[src]);
 if(G.source==="components"){var q=h("input",{type:"search",placeholder:"glob or expression (empty: all)",value:G.q});q.addEventListener("keydown",function(e){if(e.key==="Enter"){G.q=q.value;G.view.open("");}});
  q.setAttribute("size","60");bar_.appendChild(q);bar_.appendChild(h("button",{text:"Draw",onclick:function(){G.q=q.value;G.view.open("");}}));bar_.appendChild(check("amd64","amd64"));bar_.appendChild(check("aarch64","aarch64"));}
 else{var ab=h("select",{id:"gabi",onchange:function(){G.abi=this.value;G.view.open("");}},[h("option",{value:"amd64",text:"amd64"}),h("option",{value:"aarch64",text:"aarch64"})]);ab.value=G.abi||"amd64";bar_.appendChild(ab);
  var cb=h("input",{type:"checkbox"});cb.checked=G.built;cb.addEventListener("change",function(){G.built=cb.checked;G.view.reload(false);});bar_.appendChild(h("label",{},[cb,h("span",{text:" show what is built too"})]));}
 root.appendChild(bar_);var box=h("div");root.appendChild(box);G.view=dagView(box,{url:graphURL,panel:graphPanel});
 get("/api/runs").then(function(j){G.runs=j.runs||[];G.runs.forEach(function(r){src.appendChild(h("option",{value:r.run_id,text:"release run: "+r.run_id+" ("+(r.live?r.stage:r.stale?"not heard from":r.stage)+")"}));});src.value=G.source==="run"?G.run:"";
  if(G.source==="run"){var r=G.runs.filter(function(x){return x.run_id===G.run;})[0];if(r&&!G.abi&&(r.manifests||[]).length){G.abi=r.manifests[0].abi;var s=$("gabi");if(s)s.value=G.abi;}G.view.reload(false);}}).catch(function(){});
 if(G.source==="components")G.view.reload(false);}
setInterval(function(){if(route()==="/graph"&&G.source==="run"&&G.view&&$("graphf"))G.view.reload(true);},10000);
// The log of one task, from the worker that holds it.
var LOG={worker:"",id:"",timer:null};
function openLog(worker,id){location.hash="#/log/"+encodeURIComponent(worker)+"/"+encodeURIComponent(id);}
function logURL(all){return "/api/tasklog?worker="+encodeURIComponent(LOG.worker)+"&id="+encodeURIComponent(LOG.id)+(all?"&all=1":"");}
function pollLog(){var pre=$("tasklog");if(!pre||!TOKEN&&!pre.dataset.first)return;delete pre.dataset.first;var stick=pre.scrollTop+pre.clientHeight>=pre.scrollHeight-4;
 authFetch(logURL(false)).then(function(r){var skipped=+r.headers.get("X-Log-Skipped")||0;return r.text().then(function(t){if(!$("tasklog"))return;pre.textContent=(skipped?"["+skipped+" bytes before this: use \"save full log\"]\n":"")+(t||"(nothing written yet)");if(stick)pre.scrollTop=pre.scrollHeight;});}).catch(function(){pre.textContent="the log needs the controls token";});}
function renderLog(root,worker,id){LOG.worker=worker;LOG.id=id;root.appendChild(h("p",{},[h("a",{href:"#/tasks",text:"< tasks"})]));root.appendChild(h("h2",{text:"Log of "+id+" on "+worker}));
 root.appendChild(h("div",{class:"filters",id:"logf"},[h("button",{text:"save full log",onclick:function(){download("/api/tasklog",{worker:worker,id:id,all:"1"});}}),h("button",{text:"refresh",onclick:function(){var p=$("tasklog");p.dataset.first="1";pollLog();}})]));
 var pre=h("pre",{id:"tasklog",class:"out",text:"loading..."});pre.style.maxHeight="70vh";pre.dataset.first="1";root.appendChild(pre);pollLog();}
setInterval(pollLog,4000);
function route(){var p=location.hash.replace(/^#/,"")||"/";if(p==="/"&&/^\/(components|graph|worker|tasks|builds|build)/.test(location.pathname)){p=location.pathname;}return p;}
function render(){var p=route(),m,root=$("view"),same=S.last===p&&!!(S.fleet&&S.fleet.controls)===S.lastControls,kept=(p==="/tasks"&&S.last===p&&$("tf"))||(same&&((p==="/components"&&$("compf"))||(p==="/graph"&&$("graphf"))||(/^\/log\//.test(p)&&$("logf"))));
 if(!kept)root.textContent="";S.lastControls=!!(S.fleet&&S.fleet.controls);S.last=p;var f=S.fleet;
 ["workers","tasks","builds","components","graph"].forEach(function(n){$("nav-"+n).className=(n==="workers"&&(p==="/"||/^\/worker/.test(p)))||p==="/"+n||(n==="builds"&&/^\/build\//.test(p))||(n==="tasks"&&/^\/log\//.test(p))?"on":"";});
 var sum=(f||{}).summary||{},hs=sum.health||{};$("chips").textContent="";
 [[(sum.workers||0)+" nodes"],[(hs.live||0)+" live"],[(hs.polling||0)+" polling"],[(hs.stale||0)+" stale"],[(hs.unreachable||0)+" unreachable"],[(sum.running||0)+" running"],[(sum.queued||0)+" queued"]].forEach(function(c){$("chips").appendChild(h("span",{class:"chip",text:c[0]}));});
 $("conn").className="dot "+(S.conn==="live"?"live":S.conn==="down"?"bad":"");$("connt").textContent=S.conn==="live"?"live":S.conn==="down"?"reconnecting":"connecting";
 if(f&&f.title){document.title=f.title;$("ttl").textContent=f.title;}
 if(kept&&p!=="/tasks")return;
 if(p==="/components")renderComponents(root);else if(p==="/graph")renderGraph(root);else if((m=p.match(/^\/log\/([^\/]+)\/(.+)$/)))renderLog(root,decodeURIComponent(m[1]),decodeURIComponent(m[2]));else if(p==="/"||p==="")renderWorkers(root);else if(p==="/tasks")renderTasks(root);else if(p==="/builds")renderBuilds(root);
 else if((m=p.match(/^\/worker\/(.+)$/)))renderWorker(root,decodeURIComponent(m[1]));else if((m=p.match(/^\/build\/(.+)$/)))renderBuild(root,decodeURIComponent(m[1]));else renderWorkers(root);}
function pollWorker(){var m=route().match(/^\/worker\/(.+)$/);if(!m)return;var name=decodeURIComponent(m[1]);
 fetch("/api/worker/"+encodeURIComponent(name)).then(function(r){return r.ok?r.json():null;}).then(function(j){if(j){S.worker=j;if(route().indexOf("/worker/")===0)render();}}).catch(function(){});}
function connect(){var es=new EventSource("/events");es.addEventListener("snapshot",function(e){try{var d=JSON.parse(e.data);S.fleet=d.fleet;S.builds=d.builds;S.tasks=d.tasks;S.conn="live";pushHist();render();}catch(x){}});
 es.onerror=function(){S.conn="down";render();};es.onopen=function(){S.conn="live";};}
function theme(){var t=document.documentElement.getAttribute("data-theme");var next=t==="dark"?"light":"dark";document.documentElement.setAttribute("data-theme",next);try{localStorage.setItem("theme",next);}catch(x){}}
window.addEventListener("hashchange",function(){S.worker=null;render();pollWorker();pollComponents();});
document.addEventListener("DOMContentLoaded",function(){try{var t=localStorage.getItem("theme");if(t)document.documentElement.setAttribute("data-theme",t);}catch(x){}
 $("themebtn").addEventListener("click",theme);render();connect();pollWorker();setInterval(pollWorker,3000);pollComponents();setInterval(pollComponents,3000);});
)JS";

const char* ui_fleet_service_page() {
  static const std::string page = std::string(
      "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
      "<title>farm fleet</title><style>") + kCss + ui_fleet_dag_css() +
      "</style></head><body><header><h1 id=\"ttl\">farm fleet</h1><nav><a id=\"nav-workers\" href=\"#/\">Workers</a><a id=\"nav-tasks\" href=\"#/tasks\">Tasks</a>"
      "<a id=\"nav-builds\" href=\"#/builds\">Builds</a><a id=\"nav-components\" href=\"#/components\">Components</a><a id=\"nav-graph\" href=\"#/graph\">Graph</a></nav><span id=\"chips\"></span><span class=\"sp\"></span>"
      "<span class=\"mut\"><span id=\"conn\" class=\"dot\"></span><span id=\"connt\">connecting</span></span><button id=\"themebtn\" title=\"light or dark\">theme</button></header>"
      "<main id=\"view\"></main><script>" + kJs + ui_fleet_dag_js() + "</script></body></html>";
  return page.c_str();
}

}  // namespace farmd
