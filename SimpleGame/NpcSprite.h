#pragma once
namespace Tutorial {
class Actor;
enum class OutfitGroup { Civilian,Corporate,Outlaw,Medical,Security };
struct NpcAppearance {
    int hat=-1,hair=0,upper=0,lower=0;
    unsigned palette=0;
    OutfitGroup outfit=OutfitGroup::Civilian;
    bool robot=false;
};
NpcAppearance MakeNpcAppearance(unsigned seed,OutfitGroup group,bool robot=false);
void DrawNpcSprite(const Actor& actor,float worldYaw,float time);
}
