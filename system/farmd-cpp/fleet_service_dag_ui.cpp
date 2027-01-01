// SPDX-License-Identifier: BSD-2-Clause
// The DAG view of the fleet page: one component for the dependencies of components and for what a release has still to build. The service folds the graph
// (fleet_dag.hpp) so that a view is never more than about a hundred boxes; this lays them out in columns (a dependency left of what needs it), draws them
// in SVG with pan and zoom, and opens a folder when it is clicked. Text is set with textContent only.
namespace farmd {

const char* ui_fleet_dag_css() {
  return R"CSS(
.dagwrap{background:var(--card);border:1px solid var(--line);border-radius:10px;height:68vh;min-height:360px;overflow:hidden;position:relative;touch-action:none}
.dagwrap svg{width:100%;height:100%;cursor:grab;user-select:none}.dagwrap svg.drag{cursor:grabbing}
.dag-node rect.box{fill:var(--card);stroke:var(--mut);stroke-width:1}.dag-node{cursor:pointer}.dag-node text{fill:var(--fg);font-size:12px}.dag-node text.sub{fill:var(--mut);font-size:10px}
.dag-node.sel rect.box{stroke:var(--acc);stroke-width:2.5}.dag-node.ext rect.box{stroke-dasharray:4 3}.dag-node.folder rect.box{fill:var(--bar)}.dag-node.on rect.box{stroke:var(--fg);stroke-width:2.5}
.dag-edge{fill:none;stroke:var(--mut);opacity:.35}.dag-edge.faint{opacity:.13}.dag-edge.hi{stroke:var(--acc);opacity:1}.dag-edge.back{stroke-dasharray:5 4}
.st-built{fill:var(--ok)}.st-running{fill:var(--acc)}.st-ready{fill:var(--warn)}.st-waiting{fill:var(--mut)}.st-failed{fill:var(--bad)}.st-blocked{fill:#8e44ad}
.key{display:inline-block;width:10px;height:10px;border-radius:2px;margin-right:4px}.k-built{background:var(--ok)}.k-running{background:var(--acc)}.k-ready{background:var(--warn)}.k-waiting{background:var(--mut)}.k-failed{background:var(--bad)}.k-blocked{background:#8e44ad}
.crumbs button{border:0;background:none;color:var(--acc);padding:2px 4px}.dagpanel{position:absolute;right:10px;top:10px;max-width:min(430px,90%);box-shadow:0 2px 10px rgba(0,0,0,.25)}
)CSS";
}

const char* ui_fleet_dag_js() {
  return R"JS(
var DAG_STATES=["built","running","ready","waiting","failed","blocked"],SVGNS="http://www.w3.org/2000/svg";
function svgEl(t,a,txt){var e=document.createElementNS(SVGNS,t);for(var k in a||{})e.setAttribute(k,a[k]);if(txt!=null)e.textContent=txt;return e;}
function clip(s,n){return s.length>n?"\u2026"+s.slice(s.length-n+1):s;}
// Columns: a node is one to the right of the deepest thing it depends on. A cycle between folders is broken where it is found (drawn dashed).
function dagLayout(nodes,edges){var by={},out={},back={},level={},mark={};nodes.forEach(function(n){by[n.id]=n;out[n.id]=[];});
 edges.forEach(function(e){if(by[e.from]&&by[e.to])out[e.from].push(e.to);});
 function depth(id){if(mark[id]===2)return level[id];mark[id]=1;var l=0;out[id].forEach(function(d){if(mark[d]===1){back[id+"\n"+d]=1;return;}l=Math.max(l,depth(d)+1);});mark[id]=2;level[id]=l;return l;}
 nodes.forEach(function(n){depth(n.id);});
 // A long chain of folders is unreadably wide: beyond eight columns, neighbouring levels share one.
 var top=0;nodes.forEach(function(n){top=Math.max(top,level[n.id]);});if(top>7)nodes.forEach(function(n){level[n.id]=Math.round(level[n.id]*7/top);});
 var cols=[];nodes.forEach(function(n){(cols[level[n.id]]=cols[level[n.id]]||[]).push(n.id);});cols=cols.filter(Boolean);
 var near={};nodes.forEach(function(n){near[n.id]=[];});edges.forEach(function(e){if(by[e.from]&&by[e.to]){near[e.from].push(e.to);near[e.to].push(e.from);}});
 var row={};cols.forEach(function(c){c.sort();c.forEach(function(id,i){row[id]=i/(c.length||1);});});
 for(var pass=0;pass<6;pass++)(pass%2?cols.slice().reverse():cols).forEach(function(c){var key={};c.forEach(function(id){var s=near[id];key[id]=s.length?s.reduce(function(a,x){return a+row[x];},0)/s.length:row[id];});
  c.sort(function(a,b){return key[a]-key[b]||(a<b?-1:1);});c.forEach(function(id,i){row[id]=(i+0.5)/c.length;});});
 var pos={},x=0,H=52,W=210,most=18,tall=0;cols.forEach(function(c){tall=Math.max(tall,Math.min(most,c.length));});
 cols.forEach(function(c){var subs=Math.ceil(c.length/most);for(var i=0;i<c.length;i++){var s=Math.floor(i/most),n=Math.min(most,c.length-s*most);pos[c[i]]={x:x+s*(W+14),y:(i%most)*H+(tall-n)*H/2};}x+=subs*(W+14)+66;});
 return {pos:pos,back:back,w:x,h:tall*H,nw:W,nh:40};}
// dagView(box, {url: function(focus) -> URL, panel: function(node, view) -> element or null}) -> {reload(), open(focus)}
function dagView(box,opts){var V={focus:opts.focus||"",data:null,view:null,picked:null,seq:0};
 var crumbs=h("div",{class:"crumbs mut"}),info=h("div",{class:"mut"}),wrap=h("div",{class:"dagwrap"});box.appendChild(crumbs);box.appendChild(info);box.appendChild(wrap);
 var svg=svgEl("svg"),root=svgEl("g"),panel=h("div",{class:"card dagpanel"});panel.style.display="none";
 var defs=svgEl("defs"),mk=svgEl("marker",{id:"arr",viewBox:"0 0 8 8",refX:"7",refY:"4",markerWidth:"7",markerHeight:"7",orient:"auto"});mk.appendChild(svgEl("path",{d:"M0 0L8 4L0 8z",fill:"#888"}));defs.appendChild(mk);
 svg.appendChild(defs);svg.appendChild(root);wrap.appendChild(svg);wrap.appendChild(panel);
 var tools=h("div",{class:"filters"},[h("button",{text:"fit",onclick:function(){fit();}}),h("button",{text:"+",onclick:function(){zoom(1.25);}}),h("button",{text:"\u2212",onclick:function(){zoom(0.8);}})]);box.appendChild(tools);
 function apply(){if(V.view)root.setAttribute("transform","translate("+V.view.x+","+V.view.y+") scale("+V.view.k+")");}
 function fit(){var L=V.layout;if(!L)return;var r=svg.getBoundingClientRect(),w=r.width||900,hh=r.height||500,k=Math.min(1.2,(w-40)/Math.max(1,L.w),(hh-40)/Math.max(1,L.h));k=Math.max(k,0.25);V.view={k:k,x:Math.max(20,(w-L.w*k)/2),y:Math.max(20,(hh-L.h*k)/2)};apply();}
 function zoom(f,cx,cy){if(!V.view)return;var r=svg.getBoundingClientRect();if(cx==null){cx=r.width/2;cy=r.height/2;}var k=Math.max(0.1,Math.min(4,V.view.k*f));f=k/V.view.k;V.view={k:k,x:cx-(cx-V.view.x)*f,y:cy-(cy-V.view.y)*f};apply();}
 svg.addEventListener("wheel",function(e){e.preventDefault();var r=svg.getBoundingClientRect();zoom(e.deltaY<0?1.15:0.87,e.clientX-r.left,e.clientY-r.top);},{passive:false});
 var drag=null;svg.addEventListener("pointerdown",function(e){drag={x:e.clientX,y:e.clientY,moved:false};});
 window.addEventListener("pointermove",function(e){if(!drag||!V.view)return;var dx=e.clientX-drag.x,dy=e.clientY-drag.y;if(!drag.moved&&Math.abs(dx)+Math.abs(dy)<4)return;drag.moved=true;svg.setAttribute("class","drag");V.view.x+=dx;V.view.y+=dy;drag.x=e.clientX;drag.y=e.clientY;apply();});
 window.addEventListener("pointerup",function(){svg.removeAttribute("class");setTimeout(function(){drag=null;},0);});
 function showPanel(n){V.picked=n?n.id:null;panel.textContent="";var e=n&&opts.panel?opts.panel(n,V):null;panel.style.display=e?"":"none";if(e){panel.appendChild(h("div",{class:"row"},[h("strong",{class:"args",text:n.id}),h("button",{text:"\u00d7",onclick:function(){showPanel(null);draw();}})]));panel.appendChild(e);}}
 function drawCrumbs(){crumbs.textContent="";var parts=[["",'all']],f=V.focus;if(f){var s=f.slice(2),acc="//";s.split("/").forEach(function(p,i){acc+=(i?"/":"")+p;parts.push([acc,p]);});}
  parts.forEach(function(p,i){if(i)crumbs.appendChild(document.createTextNode("/"));crumbs.appendChild(h("button",{text:p[1],onclick:function(){V.open(p[0]);}}));});}
 function draw(){var D=V.data;root.textContent="";info.textContent="";if(!D)return;
  if(!D.ok){info.appendChild(h("div",{class:"note",text:D.error}));return;}
  var line=[h("span",{text:D.total+" nodes here, in "+D.nodes.length+" boxes"+(D.matched!=null?" ("+D.matched+" matched the pattern)":"")+(D.built!=null?"; "+D.built+" of "+D.graph_nodes+" already built":"")+(D.inferred?" (graph matched to this run by its contents)":"")+"  "})];
  DAG_STATES.forEach(function(s){if(D.states[s])line.push(h("span",{},[h("span",{class:"key k-"+s}),h("span",{text:s+" "+D.states[s]+"  "})]));});line.forEach(function(x){info.appendChild(x);});if(D.note)info.appendChild(h("div",{class:"note",text:D.note}));
  var L=V.layout=dagLayout(D.nodes,D.edges),paths=[];
  var dense=D.edges.length>150;D.edges.forEach(function(e){var a=L.pos[e.to],b=L.pos[e.from];if(!a||!b)return;var x1=a.x+L.nw,y1=a.y+L.nh/2,x2=b.x,y2=b.y+L.nh/2,m=Math.max(30,(x2-x1)/2);
   var p=svgEl("path",{class:"dag-edge"+(dense?" faint":"")+(L.back[e.from+"\n"+e.to]?" back":""),d:"M"+x1+" "+y1+"C"+(x1+m)+" "+y1+" "+(x2-m)+" "+y2+" "+x2+" "+y2,"stroke-width":Math.min(5,1+Math.log(e.count)/2),"marker-end":"url(#arr)"});root.appendChild(p);paths.push([e,p]);});
  function light(id){paths.forEach(function(q){var on=id&&(q[0].from===id||q[0].to===id);q[1].classList.toggle("hi",!!on);});}
  D.nodes.forEach(function(n){var p=L.pos[n.id];if(!p)return;var g=svgEl("g",{class:"dag-node"+(n.folder?" folder":"")+(n.selected?" sel":"")+(n.external?" ext":"")+(V.picked===n.id?" on":""),transform:"translate("+p.x+","+p.y+")",tabindex:"0"});
   g.appendChild(svgEl("title",{},n.id+"\n"+n.count+" node(s)"+DAG_STATES.filter(function(s){return n.states[s];}).map(function(s){return "\n"+s+": "+n.states[s];}).join("")));
   g.appendChild(svgEl("rect",{class:"box",width:L.nw,height:L.nh,rx:n.folder?9:4}));
   g.appendChild(svgEl("text",{x:8,y:16},clip(n.name,32)));
   g.appendChild(svgEl("text",{x:8,y:30,class:"sub"},(n.folder?n.count+" inside, click to open":n.count>1?n.count+" targets":n.external?"outside this folder":"")+(n.selected&&n.count>1?" \u00b7 "+n.selected+" matched":"")));
   var x=0,tot=0;DAG_STATES.forEach(function(s){tot+=n.states[s]||0;});DAG_STATES.forEach(function(s){if(!n.states[s])return;var w=(L.nw-8)*n.states[s]/tot;g.appendChild(svgEl("rect",{class:"st-"+s,x:4+x,y:L.nh-5,width:Math.max(2,w),height:3}));x+=w;});
   g.addEventListener("pointerenter",function(){light(n.id);});g.addEventListener("pointerleave",function(){light(V.picked);});
   function pick(){if(drag&&drag.moved)return;if(n.folder&&!n.external)V.open(n.id);else{showPanel(n);draw();}}
   g.addEventListener("click",pick);g.addEventListener("keydown",function(e){if(e.key==="Enter")pick();});root.appendChild(g);});
  if(!D.nodes.length)info.appendChild(h("div",{class:"note",text:D.built!=null?"nothing is left to build":"nothing matches"}));light(V.picked);}
 V.reload=function(keep){var seq=++V.seq;if(!keep){info.textContent="";info.appendChild(h("div",{class:"note",text:"drawing\u2026 (the first dependency query takes two or three minutes)"}));root.textContent="";}
  fetch(opts.url(V.focus)).then(function(r){return r.json();}).then(function(j){if(seq!==V.seq)return;var first=!keep||!V.view;V.data=j;draw();if(first)fit();else apply();}).catch(function(){if(seq!==V.seq)return;info.textContent="the service did not answer";});};
 V.open=function(f,quiet){if(!quiet&&opts.opening&&f!==V.focus)opts.opening(f);V.focus=f;showPanel(null);drawCrumbs();V.reload(false);};
 V.close=function(){showPanel(null);};
 drawCrumbs();return V;}
)JS";
}

}  // namespace farmd
