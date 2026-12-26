// SPDX-License-Identifier: BSD-2-Clause
// Build/test-only preflight. Symbol closure is not a substitute for boot or KBI
// qualification. Reads files and invokes nm without a shell; changes no system state.
#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using dnix::Json;
namespace fs = std::filesystem;
struct Artifact {
  fs::path path;
  std::string label, install, sha;
  std::set<std::string> defined, required;
  uint64_t size = 0;
};
Json str(const std::string &s) { Json j; j.type=Json::String; j.s=s; return j; }
Json array() { Json j; j.type=Json::Array; return j; }
Json object() { Json j; j.type=Json::Object; return j; }
void require(bool ok,const std::string &message) { if(!ok) throw std::runtime_error(message); }
std::string string_field(const Json &j,const std::string &key) {
  const auto &v=j.at(key);
  require(v.type==Json::String && !v.s.empty(),"invalid string field: "+key);
  return v.s;
}
bool safe_install(const std::string &s) {
  fs::path p(s);
  if(p.parent_path()!=fs::path("boot/kernel") && p.parent_path()!=fs::path("boot/modules")) return false;
  std::string n=p.filename().string();
  return n.size()>3 && n.substr(n.size()-3)==".ko" &&
    std::all_of(n.begin(),n.end(),[](unsigned char c){return (c>='a'&&c<='z') ||
      (c>='A'&&c<='Z') || (c>='0'&&c<='9') || c=='_' || c=='-' || c=='.';});
}
void inspect(Artifact &a,bool kernel,bool leak_locals) {
  require(fs::is_regular_file(a.path),"missing artifact: "+a.path.string());
  std::ifstream f(a.path,std::ios::binary);
  std::array<unsigned char,64> h{};
  require(bool(f.read(reinterpret_cast<char *>(h.data()),h.size())),"short ELF: "+a.path.string());
  require(h[0]==0x7f && h[1]=='E' && h[2]=='L' && h[3]=='F' && h[4]==2 && h[5]==1,
    "expected little-endian ELF64: "+a.path.string());
  unsigned type=h[16] | unsigned(h[17])<<8, machine=h[18] | unsigned(h[19])<<8;
  require(machine==62,"expected amd64 artifact: "+a.path.string());
  require(kernel ? type==2 : type==1,"incorrect ELF type: "+a.path.string());
  dnix::Sha256 sha;
  sha.update(h.data(),h.size()); a.size=h.size();
  char chunk[65536];
  while(f.read(chunk,sizeof(chunk)) || f.gcount()) {
    auto n=static_cast<size_t>(f.gcount()); sha.update(chunk,n); a.size+=n;
  }
  require(f.eof(),"artifact read failed: "+a.path.string());
  a.sha=dnix::hex(sha.finish());
  std::string output,error;
  std::vector<std::string> command={"nm","-P"};
  // FreeBSD's link_elf_obj loader can expose local module symbols. The kernel
  // itself uses the global symbol table; never add its private symbols.
  if(kernel || !leak_locals) command.push_back("-g");
  command.push_back(a.path.string());
  int rc=bt::run_capture(command,"",&output,&error,30000);
  require(rc==0,"nm failed: "+a.path.string()+": "+error);
  std::istringstream lines(output);
  for(std::string line;std::getline(lines,line);) {
    std::istringstream row(line); std::string name,type_name;
    if(!(row>>name>>type_name) || type_name.size()!=1) continue;
    char t=type_name[0];
    if(t=='U') a.required.insert(name);
    else if(t!='w' && t!='v' && t!='?') a.defined.insert(name);
  }
  if(kernel) require(!a.defined.empty(),"kernel has no global symbols: "+a.path.string());
}
Json describe(const Artifact &a) {
  Json j=object();
  j.set("artifact",str(a.path.string())); j.set("sha256",str(a.sha));
  if(!a.label.empty()) j.set("label",str(a.label));
  if(!a.install.empty()) j.set("install_path",str(a.install));
  return j;
}
int run(int argc,char **argv) {
  bool leak_locals=argc>1 && std::string(argv[1])=="--leak-locals";
  if(leak_locals) { --argc; ++argv; }
  require(argc==4 || argc==5,"usage: check-artifacts [--leak-locals] KERNEL MODULE_MANIFEST EXECROOT [FIRMWARE_INVENTORY_TSV]");
  Artifact kernel; kernel.path=fs::absolute(argv[1]); inspect(kernel,true,false);
  Json manifest=Json::parse(bt::read_file(argv[2]));
  require(string_field(manifest,"format")=="daemonarchy-kernel-module-set/1","wrong manifest format");
  require(string_field(manifest,"arch")=="amd64","unsupported manifest architecture");
  const auto &items=manifest.at("modules");
  require(items.type==Json::Array && !items.a.empty(),"empty module set");
  std::vector<Artifact> modules;
  std::set<std::string> installs,names;
  for(const auto &row:items.a) {
    Artifact a;
    a.label=string_field(row,"label"); a.install=string_field(row,"install_path");
    require(safe_install(a.install),"unsafe install path: "+a.install);
    require(installs.insert(a.install).second && names.insert(fs::path(a.install).filename().string()).second,
      "duplicate module destination: "+a.install);
    fs::path p=string_field(row,"artifact");
    a.path=fs::absolute(p.is_absolute()?p:fs::path(argv[3])/p);
    inspect(a,false,leak_locals); modules.push_back(std::move(a));
  }
  if(argc==5) {
    std::istringstream lines(bt::read_file(argv[4]));
    for(std::string line;std::getline(lines,line);) {
      auto first=line.find('\t'),second=first==std::string::npos?first:line.find('\t',first+1);
      require(second!=std::string::npos,"invalid inventory row");
      std::string name=line.substr(0,first);
      if(name.rfind("amdgpu_",0)!=0 || name.size()<7 || name.substr(name.size()-7)!="_bin.ko") continue;
      Artifact a; a.path=line.substr(first+1,second-first-1); a.install="boot/modules/"+name;
      require(safe_install(a.install) && names.insert(name).second,"duplicate or invalid firmware: "+name);
      a.label="retained-installed-firmware"; inspect(a,false,leak_locals);
      require(a.sha==line.substr(second+1),"firmware changed since inventory: "+name);
      modules.push_back(std::move(a));
    }
  }
  std::set<std::string> provided=kernel.defined;
  // kern_linker.c supplies this per-module descriptor during relocation.
  provided.insert("__this_linker_file");
  for(const auto &a:modules) provided.insert(a.defined.begin(),a.defined.end());
  Json result=object(), list=array(), missing=array();
  result.set("format",str("daemonarchy-kernel-boot-preflight/1"));
  result.set("kernel",describe(kernel));
  Json local_lookup; local_lookup.type=Json::Bool; local_lookup.b=leak_locals;
  result.set("loader_local_symbol_lookup",local_lookup);
  for(const auto &a:modules) {
    list.a.push_back(describe(a));
    for(const auto &name:a.required) if(!provided.count(name)) {
      Json j=object(); j.set("artifact",str(a.path.string())); j.set("symbol",str(name));
      missing.a.push_back(std::move(j));
    }
  }
  result.set("modules",std::move(list));
  Json passed; passed.type=Json::Bool; passed.b=missing.a.empty();
  result.set("symbol_closure_passed",passed);
  result.set("unresolved",std::move(missing));
  std::cout<<result.pretty()<<'\n';
  return passed.b?0:1;
}
}
int main(int argc,char **argv) {
  try { return run(argc,argv); }
  catch(const std::exception &e) { std::cerr<<"kernel preflight: "<<e.what()<<'\n'; return 2; }
}
