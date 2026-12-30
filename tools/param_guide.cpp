// param_guide.cpp - prints the parameter table for tools/make_param_guide.py, one line per parameter, tab-separated:
//   index  id  name  kind  hidden  box  page  switch  min  max  default  choices(|)
// box / page: where it is in the editor ("" = not on the panel); switch: the id of the box's on switch
#define EXCITEBBD_DESKTOP 1
#include "ExciteBBD.cpp"
#include "editor_bind.h"
#include <cstdio>
#include <memory>
int main()
{
    using E = ExciteBBD;
    auto e = std::make_unique<E>();
    const auto secs = ebui::excSections(); const auto fr = ebui::excFrame();
    auto text = [&](int i, float p) { std::string t; const auto& q = e->param(i); if (!e->formatValue(i, p, t)) { t = q.display(p); if (!q.unit.empty()) t += " " + q.unit; } return t; };
    for (int i = 0; i < e->numParams(); ++i)
    {
        const auto& q = e->param(i);
        std::string box, page, sw;
        for (const auto& s : secs)
        {
            const bool lane = s.page == 0 || fr.pages[(size_t)s.page - 1].lane;
            if (lane != (i < E::kLanes * E::kLaneParams)) { if (!(!lane && i < E::kLanes * E::kLaneParams)) continue; }
            const int k = lane ? i % E::kLaneParams : i;
            if (std::find(s.ids.begin(), s.ids.end(), k) == s.ids.end() && !(s.slot && s.titleId == k)) continue;
            box = s.title;
            if (const size_t dot = box.find(" \u00b7"); dot != std::string::npos) box.erase(dot);
            if (s.slot) box = "ROUTINGS";
            if (s.gtabs) { std::string g = s.gtabs; for (int n = 0; n < s.gpage; ++n) g = g.substr(g.find('|') + 1); page = g.substr(0, g.find('|')); }
            if (s.enableId >= 0 && s.enableId != k) sw = e->param(lane ? i / E::kLaneParams * E::kLaneParams + s.enableId : s.enableId).id;
            break;
        }
        if (std::find(fr.headerIds.begin(), fr.headerIds.end(), i) != fr.headerIds.end()) box = "HEADER";
        std::string ch;
        if (q.kind == mpc::Param::Kind::Choice || q.kind == mpc::Param::Kind::Bool)
            for (int c = 0; c <= (int)(q.max - q.min); ++c) ch += (c ? "|" : "") + text(i, q.min + (float)c);
        const char* kind = q.kind == mpc::Param::Kind::Float ? "f" : q.kind == mpc::Param::Kind::Int ? "i" : q.kind == mpc::Param::Kind::Bool ? "b" : "c";
        std::printf("%d\t%s\t%s\t%s\t%d\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%g\t%g\t%g\n", i, q.id.c_str(), q.name.c_str(), kind, q.automatable ? 0 : 1, box.c_str(), page.c_str(), sw.c_str(),
                    text(i, q.min).c_str(), text(i, q.max).c_str(), text(i, q.def).c_str(), ch.c_str(), q.min, q.max, q.def);
    }
}
