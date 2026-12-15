// param_dump.cpp - prints every engine parameter as JSON (index, id, name, kind, default, value text at steps) for
// tools/mpc_layout.py (the MPC skin layout mockup). Build: see tools/mpc_layout.py.
#include "ExciteBBD.cpp"
#include <cstdio>
#include <memory>
static std::string js(const std::string& s){std::string o="\"";for(char c:s){if(c=='"'||c=='\\')o+='\\';if((unsigned char)c<0x20){o+=' ';continue;}o+=c;}return o+"\"";}
int main(){
  auto e=std::make_unique<ExciteBBD>();
  int n=e->numParams();
  std::printf("{\"laneParams\":%d,\"params\":[\n",(int)ExciteBBD::kLaneParams);
  for(int i=0;i<n;i++){const mpc::Param&q=e->param(i);
    const char* k=q.kind==mpc::Param::Kind::Float?"f":q.kind==mpc::Param::Kind::Int?"i":q.kind==mpc::Param::Kind::Bool?"b":"c";
    std::printf("%s{\"i\":%d,\"id\":%s,\"n\":%s,\"k\":\"%s\",\"d\":%.5f,\"bi\":%d,\"t\":[",i?",":"",i,js(q.id).c_str(),js(q.name).c_str(),k,q.toNormalised(q.def),(q.min<0&&q.max>0)?1:0);
    int steps=q.kind==mpc::Param::Kind::Choice?(int)q.choices.size():q.kind==mpc::Param::Kind::Bool?2:q.kind==mpc::Param::Kind::Int?std::min(301,(int)(q.max-q.min)+1):41;
    if(steps<2)steps=2;
    for(int s=0;s<steps;s++){float nv=(float)s/(steps-1);float p=q.toPlain(nv);std::string t;if(!e->formatValue(i,p,t)){t=q.display(p);if(!q.unit.empty())t+=" "+q.unit;}std::printf("%s%s",s?",":"",js(t).c_str());}
    std::printf("]}\n");}
  std::printf("]}\n");}
