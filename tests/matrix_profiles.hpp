#pragma once
#include <array>

namespace matrix {
struct Pilot { const char* name; float fast,slow,radius; bool typeB; };
// Movement parameters in New Classic. Shot damage in the fixtures is a proxy.
inline constexpr std::array<Pilot,4> pilots{{
    {"Reimu A",4,2,1.25f,false}, {"Reimu B",4,2,1.25f,true},
    {"Marisa A",5,2.5f,1.25f,false}, {"Marisa B",5,2.5f,1.25f,true}
}};
struct Mode { const char* name; bool score,rage,oneCC,human; };
// RAGE requires Score priority. RAGE and 1CC each suppress Humanizer.
inline constexpr std::array<Mode,8> modes{{
    {"Plain",false,false,false,false}, {"Plain+Humanizer",false,false,false,true},
    {"Score",true,false,false,false}, {"Score+Humanizer",true,false,false,true},
    {"RAGE",true,true,false,false}, {"Plain+1CC",false,false,true,false},
    {"Score+1CC",true,false,true,false}, {"RAGE+1CC",true,true,true,false}
}};
}
