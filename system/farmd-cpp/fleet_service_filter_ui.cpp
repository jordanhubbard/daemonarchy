// SPDX-License-Identifier: BSD-2-Clause
// The query builder of the Components page: quick filters and nested AND / OR / NOT blocks of conditions, kept in step with the expression that
// `farmctl list` takes. The expression is parsed only by the server (component_query.cpp), which returns the tree these blocks are drawn from.

namespace farmd {

const char* ui_fleet_filter_css() {
  return R"CSS(
.qpanel{margin-bottom:12px}.qbar{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin-bottom:10px;position:relative}.qbar .on{border-color:var(--acc);color:var(--acc);font-weight:600}
.qmenu{position:absolute;top:100%;left:0;z-index:20;background:var(--card);border:1px solid var(--line);border-radius:8px;box-shadow:0 8px 28px rgba(0,0,0,.25);padding:8px;width:300px;max-height:340px;overflow:auto}
.qmenu label{display:flex;gap:8px;padding:3px 2px;cursor:pointer}.qmenu label span:last-child{margin-left:auto;color:var(--mut)}.qmenu input[type=search]{width:100%;margin-bottom:6px}
.qgroup{border:1px solid var(--line);border-left:4px solid var(--acc);border-radius:8px;padding:8px 10px;background:var(--bg);margin:4px 0}.qgroup.or{border-left-color:var(--warn)}.qgroup.neg{border-left-color:var(--bad)}
.qhead,.qrow,.qfoot{display:flex;flex-wrap:wrap;gap:6px;align-items:center}.qrow{margin:4px 0}.qjoin{font-size:11px;font-weight:700;color:var(--mut);margin:0 0 0 6px}
.qnot{font-size:12px;font-weight:700;opacity:.45}.qnot.on{opacity:1;border-color:var(--bad);color:var(--bad)}.qseg button{border-radius:0}.qseg button:first-child{border-radius:6px 0 0 6px}.qseg button:last-child{border-radius:0 6px 6px 0}
.qseg button.on{background:var(--acc);border-color:var(--acc);color:#fff}.qn{font-size:12px;color:var(--mut);background:var(--bar);border-radius:10px;padding:1px 8px}.qn.zero{color:var(--bad)}
.qcount{font-size:20px;font-weight:700}.qtext{display:flex;gap:8px;align-items:center;margin-top:10px}.qtext input{flex:1;font-family:ui-monospace,monospace}.qerr{color:var(--bad);margin-top:4px}
.qactions{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin-top:10px}
)CSS";
}

const char* ui_fleet_filter_js() {
  return R"JS(
var QPROPS=[["any","name or path",["~=","=","!="]],["name","name",["~=","=","!="]],["category","category",["=","!=","~="]],["kind","kind",["=","!=","~="]],
 ["license","license",["=","!=","~="]],["manifest","in manifest",["=","!="]],["depends_on","depends on",["=","~=","!="]],["depended_by","is depended on by",["=","~=","!="]],
 ["built","built for",["=","!="]],["packaged","packaged for",["=","!="]],["version","version",["~=","=","!="]],["origin","origin",["~=","=","!="]],["label","label",["~=","=","!="]],["path","package path",["~=","=","!="]]];
var QOPS={"=":"= is","!=":"!= is not","~=":"~= matches"},QPICK={category:1,kind:1,license:1,manifest:1,built:1,packaged:1};
var QQUICK=[["category","Category"],["kind","Kind"],["license","License"],["manifest","Manifest"],["built","Built for"],["packaged","Packaged for"]];
var Q={id:0,root:null,vals:{},counts:{},open:true,menu:"",timer:null,err:""};
function qRow(prop,cmp,value){return {id:++Q.id,row:true,not:false,prop:prop||"name",cmp:cmp||"~=",value:value||""};}
function qGroup(join,kids){return {id:++Q.id,row:false,not:false,join:join||"and",closure:"",kids:kids||[]};}
Q.root=qGroup("and");
function qProp(p){return QPROPS.filter(function(x){return x[0]===p;})[0];}
function qQuote(v){if(/^[A-Za-z0-9_.\/:*?+\-\[\]]+$/.test(v)&&v!=="and"&&v!=="or"&&v!=="not")return v;return v.indexOf('"')<0?'"'+v+'"':"'"+v.split("'").join("")+"'";}
// blocks -> text; a condition without a value yet is left out
function qText(n,top){if(n.row){if(!n.value)return "";return (n.not?"not ":"")+n.prop+" "+n.cmp+" "+qQuote(n.value);}
 var parts=n.kids.map(function(k){return qText(k,false);}).filter(Boolean);if(!parts.length)return "";var s=parts.join(" "+n.join+" ");
 if(n.closure)s=n.closure+"("+s+")";else if(parts.length>1&&(!top||n.not))s="("+s+")";return (n.not?"not ":"")+s;}
// the server's parse tree -> blocks
function qFromTree(t){if(t.op==="cmp")return qRow(t.prop,t.cmp,t.value);
 if(t.op==="not"){var x=qFromTree(t.kids[0]);if(x.not)x=qGroup("and",[x]);x.not=true;return x;}
 if(t.op==="and"||t.op==="or"){var kids=[];(function take(n){n.kids.forEach(function(k){if(k.op===t.op)take(k);else kids.push(qFromTree(k));});})(t);return qGroup(t.op,kids);}
 var g=qFromTree(t.kids[0]);if(g.row||g.not||g.closure)g=qGroup("and",[g]);g.closure=t.op;return g;}
function qRootFrom(t){if(!t)return qGroup("and");var n=qFromTree(t);return n.row||n.not||n.closure?qGroup("and",[n]):n;}
// every block and condition that says something, for the counts beside them
function qParts(){var ids=[],texts=[];(function walk(n){if(n!==Q.root){var t=qText(n,false);if(t&&ids.length<60){ids.push(n.id);texts.push(t);}}if(!n.row)n.kids.forEach(walk);})(Q.root);return {ids:ids,texts:texts};}
function qValues(prop,needle,then){var key=prop+"\n"+(needle||"");if(Q.vals[key])return then(Q.vals[key]);
 get("/api/values?prop="+prop+"&q="+encodeURIComponent(needle||"")).then(function(j){if(!j.ok)return;Q.vals[key]=j.values;then(j.values);}).catch(function(){});}
// ---- changing the filter ------------------------------------------------------------------------------------------------------------
function qUrl(){var u="#/components"+(C.q?"?q="+encodeURIComponent(C.q)+(C.off?"&o="+C.off:""):C.off?"?o="+C.off:"");if(route()==="/components"&&location.hash!==u)history.replaceState(null,"",u);}
function qChanged(redraw){C.q=qText(Q.root,true);C.off=0;C.review=null;Q.err="";Q.counts={};qUrl();drawReview();if(redraw)drawFilter();else qStatus();loadList();}
function qLater(){clearTimeout(Q.timer);Q.timer=setTimeout(function(){qChanged(false);},350);}
function qClear(){Q.root=qGroup("and");Q.menu="";qChanged(true);}
// typed text, or the URL's: the blocks become what it says
function qApplyText(text,offset){get("/api/components?limit=1&q="+encodeURIComponent(text)).then(function(j){
  if(j.pending){C.q=text;C.off=offset||0;setTimeout(function(){qApplyText(text,offset);},3000);return;}
  if(!j.ok&&!j.tree){Q.err=j.error;Q.counts={};C.q=text;C.list={ok:false,error:j.error};drawFilter();drawComponents();return;}
  Q.root=qRootFrom(j.tree);Q.err="";Q.counts={};C.q=qText(Q.root,true);C.off=offset||0;qUrl();drawFilter();loadList();}).catch(function(){});}
function qFromHash(){if(route()!=="/components")return false;var m=location.hash.split("?")[1];if(!m){qUrl();return false;}var p={};m.split("&").forEach(function(kv){var i=kv.indexOf("=");p[kv.slice(0,i)]=decodeURIComponent(kv.slice(i+1));});
 var q=p.q||"",o=+p.o||0;if(q===C.q&&o===C.off)return false;qApplyText(q,o);return true;}
// ---- quick filters: they are conditions of the outermost AND block -------------------------------------------------------------------
function qQuickNode(prop){if(Q.root.join!=="and"&&Q.root.kids.length>1)return null;return Q.root.kids.filter(function(n){if(n.not)return false;if(n.row)return n.prop===prop&&n.cmp==="=";
  return !n.closure&&n.join==="or"&&n.kids.length&&n.kids.every(function(k){return k.row&&!k.not&&k.prop===prop&&k.cmp==="=";});})[0]||null;}
function qQuickValues(prop){var n=qQuickNode(prop);return !n?[]:n.row?[n.value]:n.kids.map(function(k){return k.value;});}
function qAndRoot(){if(Q.root.join!=="and"){if(Q.root.kids.length>1||Q.root.not||Q.root.closure){Q.root=qGroup("and",[Q.root]);}else Q.root.join="and";}}
function qQuickSet(prop,values){var old=qQuickNode(prop);qAndRoot();var n=!values.length?null:values.length===1?qRow(prop,"=",values[0]):qGroup("or",values.map(function(v){return qRow(prop,"=",v);}));
 var i=old?Q.root.kids.indexOf(old):-1;if(i>=0){if(n)Q.root.kids[i]=n;else Q.root.kids.splice(i,1);}else if(n)Q.root.kids.push(n);qChanged(true);}
function qSearchRow(){return Q.root.join==="and"||Q.root.kids.length<2?Q.root.kids.filter(function(n){return n.row&&!n.not&&n.prop==="any"&&n.cmp==="~=";})[0]:null;}
function qMenu(box,prop){var chosen=qQuickValues(prop),list=h("div"),find=h("input",{type:"search",placeholder:"find..."}),m=h("div",{class:"qmenu",id:"qmenu"},[find,list]);box.appendChild(m);
 function fill(){var want=find.value.toLowerCase();var show=function(vals){list.textContent="";vals.filter(function(v){return v.id.toLowerCase().indexOf(want)>=0;}).forEach(function(v){
   var cb=h("input",{type:"checkbox","data-value":v.id});cb.checked=chosen.indexOf(v.id)>=0;cb.addEventListener("change",function(){if(cb.checked)chosen.push(v.id);else chosen.splice(chosen.indexOf(v.id),1);qQuickSet(prop,chosen.slice());});
   list.appendChild(h("label",{},[cb,h("span",{text:v.id}),h("span",{text:v.count==null?"":String(v.count)})]));});};
  if(prop==="built"||prop==="packaged")show([{id:"amd64"},{id:"aarch64"}]);else qValues(prop,"",show);}
 find.addEventListener("input",fill);fill();}
function qBar(){var s=qSearchRow(),bar=h("div",{class:"qbar",id:"qbar"});
 var search=h("input",{type:"search",id:"qsearch",placeholder:"Search name or path",value:s?s.value:""});
 search.addEventListener("input",function(){var v=search.value,row=qSearchRow();if(!row&&v){qAndRoot();row=qRow("any","~=","");Q.root.kids.push(row);}if(!row)return;row.value=v;if(!v)Q.root.kids.splice(Q.root.kids.indexOf(row),1);
  clearTimeout(Q.timer);Q.timer=setTimeout(function(){qChanged(false);qBuilderOnly();},350);});
 bar.appendChild(search);
 QQUICK.forEach(function(x){var n=qQuickValues(x[0]).length;bar.appendChild(h("button",{id:"quick-"+x[0],class:n?"on":"",text:x[1]+(n?" ("+n+")":"")+" \u25be",onclick:function(e){e.stopPropagation();Q.menu=Q.menu===x[0]?"":x[0];drawFilter();}}));});
 var clear=h("button",{id:"qclear",text:"\u2715 clear filter",onclick:qClear});if(!Q.root.kids.length&&!C.q)clear.disabled=true;bar.appendChild(clear);
 bar.appendChild(h("button",{id:"qadv",text:Q.open?"Advanced filter \u25b4":"Advanced filter \u25be",class:Q.open?"on":"",onclick:function(){Q.open=!Q.open;drawFilter();}}));
 if(Q.menu)qMenu(bar,Q.menu);return bar;}
// ---- the blocks ----------------------------------------------------------------------------------------------------------------------
function qBadge(n){return h("span",{class:"qn","data-n":String(n.id)});}
function qNot(n){return h("button",{class:"qnot"+(n.not?" on":""),text:"NOT",title:"negate this "+(n.row?"condition":"block"),onclick:function(){n.not=!n.not;qChanged(true);}});}
function qSelect(cls,options,value,change){var s=h("select",{class:cls},options.map(function(o){return h("option",{value:o[0],text:o[1]});}));s.value=value;s.addEventListener("change",function(){change(s.value);});return s;}
function qValue(n){
 if(n.prop==="built"||n.prop==="packaged"||(QPICK[n.prop]&&n.cmp!=="~=")){
  var s=qSelect("qval",[["","choose..."]],"",function(v){n.value=v;qChanged(true);});
  var fill=function(vals){s.textContent="";s.appendChild(h("option",{value:"",text:"choose..."}));var seen=false;vals.forEach(function(v){seen=seen||v.id===n.value;s.appendChild(h("option",{value:v.id,text:v.id+(v.count==null?"":" ("+v.count+")")}));});
   if(n.value&&!seen)s.appendChild(h("option",{value:n.value,text:n.value}));s.value=n.value;};
  if(n.prop==="built"||n.prop==="packaged")fill([{id:"amd64"},{id:"aarch64"}]);else{if(n.value)fill([]);qValues(n.prop,"",fill);}return s;}
 var id="qdl"+n.id,dl=h("datalist",{id:id}),i=h("input",{type:"text",class:"qval",list:id,value:n.value,size:"32",placeholder:n.cmp==="~="?"text, or a glob with * ?":"value"});
 var suggest=function(){qValues(n.prop,i.value,function(vals){dl.textContent="";vals.slice(0,40).forEach(function(v){dl.appendChild(h("option",{value:v.id,text:v.count+" component(s)"}));});});};
 i.addEventListener("focus",suggest);i.addEventListener("input",function(){n.value=i.value;suggest();qLater();});return h("span",{},[i,dl]);}
function qRowView(n,parent){var remove=function(){parent.kids.splice(parent.kids.indexOf(n),1);qChanged(true);};
 return h("div",{class:"qrow"},[qNot(n),qSelect("qprop",QPROPS.map(function(p){return [p[0],p[1]];}),n.prop,function(v){n.prop=v;n.cmp=qProp(v)[2][0];n.value="";qChanged(true);}),
  qSelect("qop",qProp(n.prop)[2].map(function(o){return [o,QOPS[o]];}),n.cmp,function(v){n.cmp=v;qChanged(true);}),qValue(n),qBadge(n),h("button",{class:"qdel",text:"\u2715",title:"remove this condition",onclick:remove})]);}
function qGroupView(n,parent){var box=h("div",{class:"qgroup"+(n.join==="or"?" or":"")+(n.not?" neg":""),"data-group":String(n.id)});
 var seg=h("span",{class:"qseg"},[["and","ALL (and)"],["or","ANY (or)"]].map(function(j){return h("button",{class:"q"+j[0]+(n.join===j[0]?" on":""),text:j[1],onclick:function(){n.join=j[0];qChanged(true);}});}));
 var head=h("div",{class:"qhead"},[qNot(n),h("span",{text:"match"}),seg,h("span",{text:"of these"}),
  qSelect("qclosure",[["","(only those)"],["deps","plus everything they depend on"],["rdeps","plus everything that depends on them"]],n.closure,function(v){n.closure=v;qChanged(true);})]);
 if(parent){head.appendChild(qBadge(n));head.appendChild(h("button",{class:"qdel",text:"\u2715 remove block",onclick:function(){parent.kids.splice(parent.kids.indexOf(n),1);qChanged(true);}}));}
 box.appendChild(head);
 n.kids.forEach(function(k,i){if(i)box.appendChild(h("div",{class:"qjoin",text:n.join.toUpperCase()}));box.appendChild(k.row?qRowView(k,n):qGroupView(k,n));});
 if(!n.kids.length)box.appendChild(h("div",{class:"mut",text:parent?"an empty block: add a condition":"No filter: every component is listed. Add a condition here, or use the quick filters above."}));
 box.appendChild(h("div",{class:"qfoot"},[h("button",{class:"qadd",text:"+ condition",onclick:function(){n.kids.push(qRow());qChanged(true);}}),
  h("button",{class:"qaddg",text:"+ AND/OR block",onclick:function(){n.kids.push(qGroup(n.join==="and"?"or":"and",[qRow()]));qChanged(true);}})]));
 return box;}
function qBuilderOnly(){var old=$("qblocks");if(old){old.textContent="";if(Q.open)old.appendChild(qGroupView(Q.root,null));}qStatus();}
function qCommand(){return "farmctl list "+(C.q?"'"+C.q.split("'").join("'\\''")+"'":"--all");}
// counts, errors and the text line: everything that changes without redrawing what is being typed into
function qStatus(){var L=C.list,c=$("qcount");if(!c)return;var ok=L&&L.ok;
 c.textContent=ok?L.count+" component"+(L.count===1?"":"s")+" match":L&&L.pending?"reading the build graph...":Q.err||L&&L.error?"the filter has an error":"counting...";
 $("qtotal").textContent=ok&&C.q?"of "+L.total:"";var t=$("compq");if(t&&document.activeElement!==t)t.value=C.q;
 $("qerr").textContent=Q.err||(L&&!L.ok&&!L.pending?L.error:"")||"";
 $("qnotes").textContent=ok?(L.notes||[]).map(function(n){return "built evidence, "+n;}).join("; "):"";
 var clear=$("qclear");if(clear)clear.disabled=!Q.root.kids.length&&!C.q;
 ["buildsel","dlsel"].forEach(function(id){var b=$(id);if(!b)return;b.disabled=!ok||!L.count;b.textContent=(id==="buildsel"?"build ":"download ")+(ok?L.count:"")+" matching...";});
 document.querySelectorAll(".qn").forEach(function(e){var n=Q.counts[e.getAttribute("data-n")];e.textContent=n==null?"":n<0?"?":n+" match";e.className="qn"+(n===0?" zero":"");e.style.display=n==null?"none":"";});}
function drawFilter(){var box=$("qfilter");if(!box)return;var focus=document.activeElement&&document.activeElement.id;box.textContent="";
 box.appendChild(qBar());var menu=$("qmenu"),under=$("quick-"+Q.menu);if(menu&&under)menu.style.left=Math.max(0,Math.min(under.offsetLeft,box.clientWidth-340))+"px";
 var blocks=h("div",{id:"qblocks"});if(Q.open)blocks.appendChild(qGroupView(Q.root,null));box.appendChild(blocks);
 var text=h("input",{type:"text",id:"compq",value:C.q,placeholder:"or type an expression, e.g. manifest = desktop and not (kind = nix_pkg or name ~= test)"});
 text.addEventListener("keydown",function(e){if(e.key==="Enter")qApplyText(text.value,0);});text.addEventListener("change",function(){if(text.value!==C.q)qApplyText(text.value,0);});
 box.appendChild(h("div",{class:"qtext"},[h("span",{class:"mut",text:"as text"}),text,h("button",{id:"qcopy",text:"copy farmctl command",onclick:function(){var a=h("textarea");a.value=qCommand();document.body.appendChild(a);a.select();document.execCommand("copy");a.remove();this.textContent="copied";}})]));
 box.appendChild(h("div",{class:"mut",text:"= is, != is not, ~= matches: a glob when the value has * ? or [, otherwise any part of it, whatever the case. No regular expressions."}));
 box.appendChild(h("div",{class:"qerr",id:"qerr"}));
 var acts=h("div",{class:"qactions"},[h("span",{class:"qcount",id:"qcount"}),h("span",{class:"mut",id:"qtotal"}),h("button",{id:"qpreview",text:"preview graph",onclick:function(){showGraph(C.q);}})]);
 if(S.fleet&&S.fleet.controls){acts.appendChild(h("button",{id:"buildsel",onclick:function(){if(C.list&&C.list.ok)review("components",null,C.q,C.list.count);}}));acts.appendChild(h("button",{id:"dlsel",onclick:function(){if(C.list&&C.list.ok)review("package",null,C.q,C.list.count);}}));}
 box.appendChild(acts);box.appendChild(h("div",{class:"mut",id:"qnotes"}));qStatus();if(focus){var f=$(focus);if(f&&f.focus)f.focus();}}
document.addEventListener("click",function(e){if(Q.menu&&!(e.target.closest&&e.target.closest(".qmenu"))){Q.menu="";drawFilter();}});
)JS";
}

}  // namespace farmd
