#include "stdafx.h"
#include "Dependencies/glew.h"
#include "NpcSprite.h"
#include "Actor.h"
#include <cmath>

namespace Tutorial {
namespace {
unsigned Mix(unsigned value) {
    value=(value^(value>>16))*0x7feb352du;
    value=(value^(value>>15))*0x846ca68bu;
    return value^(value>>16);
}
void Rect(float x,float y,float w,float h,Color c) {
    glColor3f(c.r,c.g,c.b);
    glBegin(GL_QUADS);
    glVertex3f(x,y,0); glVertex3f(x+w,y,0);
    glVertex3f(x+w,y+h,0); glVertex3f(x,y+h,0); glEnd();
}
void Triangle(float x,float y,float w,float h,Color c) {
    glColor3f(c.r,c.g,c.b); glBegin(GL_TRIANGLES);
    glVertex3f(x,y,0); glVertex3f(x+w,y,0); glVertex3f(x+w*.5f,y+h,0); glEnd();
}
const Color Dark={.07f,.09f,.12f},Trim={.65f,.78f,.83f};
void Hair(int style,Color color,bool back) {
    Rect(-.19f,1.4f,.38f,.13f,color);
    switch(style) {
    case 0: Rect(-.2f,1.35f,.4f,.12f,color); break; // cropped
    case 1: Rect(-.24f,1.23f,.1f,.28f,color); Rect(.14f,1.23f,.1f,.28f,color); break;
    case 2: Triangle(-.2f,1.49f,.22f,.2f,color); Triangle(0,1.49f,.22f,.14f,color); break;
    case 3: Rect(-.05f,1.48f,.1f,.25f,color); break; // mohawk
    case 4: Rect(-.24f,1.1f,.12f,.4f,color); Rect(.12f,1.1f,.12f,.4f,color); break;
    case 5: Rect(-.1f,1.52f,.2f,.17f,color); break; // bun
    case 6: Rect(.17f,1.05f,.12f,.42f,color); break; // ponytail
    case 7: for(int i=0;i<4;++i) Rect(-.23f+i*.12f,1.43f+(i%2)*.05f,.13f,.18f,color); break;
    case 8: Triangle(-.23f,1.27f,.3f,.28f,color); break; // side swept
    case 9: for(int i=0;i<5;++i) Rect(-.23f+i*.095f,1.16f,.065f,.37f,color); break;
    }
    if(back) Rect(-.18f,1.23f,.36f,.25f,color);
}
void Hat(int style,Color color,bool back) {
    switch(style) {
    case 0: Rect(-.23f,1.48f,.46f,.14f,color); Rect(-.27f,1.47f,.54f,.05f,Trim); break; // knit cap
    case 1: Rect(-.22f,1.47f,.44f,.18f,color); Rect(-.31f,1.46f,.62f,.04f,color); break; // brim
    case 2: Rect(-.21f,1.48f,.42f,.13f,color); if(!back) Rect(.1f,1.46f,.23f,.05f,color); break;
    case 3: Triangle(-.28f,1.45f,.56f,.25f,color); break; // hood
    case 4: Rect(-.3f,1.49f,.6f,.08f,color); Rect(-.16f,1.53f,.32f,.26f,color); break;
    case 5: Rect(-.25f,1.49f,.5f,.09f,color); Rect(-.18f,1.56f,.36f,.08f,color); break;
    case 6: Rect(-.25f,1.4f,.5f,.23f,color); if(!back) Rect(-.22f,1.4f,.44f,.07f,Trim); break;
    case 7: Rect(-.23f,1.47f,.46f,.09f,color); Triangle(.16f,1.39f,.16f,.15f,color); break;
    case 8: Rect(-.22f,1.49f,.44f,.12f,color); Rect(-.29f,1.48f,.58f,.04f,Trim); break;
    case 9: Rect(-.21f,1.48f,.42f,.14f,color); Rect(-.28f,1.32f,.09f,.23f,color); Rect(.19f,1.32f,.09f,.23f,color); break;
    }
}
void Upper(int style,Color color,bool back) {
    Rect(-.25f,.65f,.5f,.53f,color);
    switch(style) {
    case 0: Rect(-.19f,1.1f,.38f,.07f,Trim); break; // tee
    case 1: Rect(-.04f,.66f,.08f,.49f,Trim); break; // zipped jacket
    case 2: Rect(-.29f,1.05f,.58f,.19f,color); Rect(-.14f,.7f,.28f,.14f,Dark); break; // hoodie
    case 3: Rect(-.3f,.42f,.6f,.35f,color); Rect(-.08f,.62f,.16f,.04f,Trim); break; // long coat
    case 4: if(!back) { Triangle(-.2f,.92f,.2f,.25f,Trim); Triangle(0,.92f,.2f,.25f,Trim); } break;
    case 5: Rect(-.2f,.88f,.4f,.045f,Trim); if(!back) Rect(.1f,1.01f,.09f,.06f,Trim); break;
    case 6: Rect(-.3f,.8f,.6f,.31f,Dark); Rect(-.2f,.84f,.4f,.06f,Trim); break; // armor
    case 7: Rect(-.18f,.52f,.36f,.51f,Dark); Rect(-.16f,1.0f,.055f,.17f,Dark); Rect(.1f,1.0f,.055f,.17f,Dark); break;
    case 8: Rect(-.26f,.45f,.52f,.3f,color); if(!back) Rect(-.025f,.7f,.05f,.45f,Dark); break; // lab coat
    case 9: Triangle(-.4f,.67f,.8f,.55f,color); Rect(-.23f,.71f,.46f,.06f,Trim); break; // poncho
    }
    if(back) Rect(-.12f,1.02f,.24f,.045f,Dark); // back yoke, no front insignia
}
void Lower(int style,Color color,float step) {
    const float widths[]={.19f,.15f,.23f,.26f,.18f,.22f,.17f,.2f,.16f,.24f};
    const float heights[]={.56f,.56f,.51f,.54f,.37f,.56f,.43f,.52f,.56f,.48f};
    for(int side=-1;side<=1;side+=2) {
        const float x=side<0?-.23f:.035f;
        const float y=.08f+step*side;
        Rect(x,y,widths[style],heights[style],color);
        Rect(x-.025f,y,.24f,.1f,Dark);
        if(style==2 || style==5) Rect(x,y+.3f,.12f,.13f,Trim);
        if(style==6 || style==9) Rect(x,y+.2f,.16f,.045f,Dark);
        if(style==1 || style==8) Rect(x+.045f,y+.12f,.025f,.38f,Trim);
        if(style==4) Rect(x,y,.21f,.2f,Dark);
    }
    if(style==3) Rect(-.29f,.4f,.58f,.25f,color); // wide culottes
    if(style==7) Rect(-.27f,.5f,.54f,.18f,Dark);
}
}
NpcAppearance MakeNpcAppearance(unsigned seed,OutfitGroup group,bool robot) {
    NpcAppearance result;
    result.outfit=group; result.robot=robot;
    unsigned h=Mix(seed);
    result.hat=h%3==0?-1:int((h>>3)%10);
    result.hair=int(Mix(h+1)%10);
    result.upper=int(Mix(h+2)%10); result.lower=int(Mix(h+3)%10);
    result.palette=Mix(h+4);
    if(group==OutfitGroup::Corporate) {
        const int hats[]={2,5,8},tops[]={4,5,8},bottoms[]={1,5,8};
        result.hat=h%3==0?-1:hats[h%3]; result.upper=tops[Mix(h+2)%3]; result.lower=bottoms[Mix(h+3)%3];
    } else if(group==OutfitGroup::Outlaw) {
        const int hats[]={0,3,7,9},tops[]={2,3,7,9},bottoms[]={2,3,6,9};
        result.hat=h%3==0?-1:hats[h%4]; result.upper=tops[Mix(h+2)%4]; result.lower=bottoms[Mix(h+3)%4];
    } else if(group==OutfitGroup::Medical) {
        result.hat=h%2?-1:8; result.upper=8; result.lower=1;
    } else if(group==OutfitGroup::Security) {
        result.hat=6; result.upper=6; result.lower=5;
    }
    return result;
}
void DrawNpcSprite(const Actor& actor,float worldYaw,float time) {
    NpcAppearance a=actor.appearance;
    auto part=[](int value) { return value<0?0:value>9?9:value; };
    a.hair=part(a.hair); a.upper=part(a.upper); a.lower=part(a.lower);
    if(a.hat<0 || a.hat>9) a.hat=-1;
    const float angle=worldYaw*.01745329252f;
    const bool back=std::sin(angle)+std::cos(angle)<0;
    const float step=actor.spriteWalking?std::sin(time*6+actor.spritePhase)*.035f:0;
    const Color colors[]={{.28f,.55f,.65f},{.62f,.25f,.38f},{.52f,.4f,.65f},{.3f,.52f,.38f},{.7f,.5f,.27f}};
    Color top=colors[a.palette%5],bottom=colors[(a.palette/5)%5];
    if(a.outfit==OutfitGroup::Corporate) { top={.21f,.31f,.43f}; bottom={.13f,.19f,.29f}; }
    if(a.outfit==OutfitGroup::Outlaw) { top={.31f,.24f,.2f}; bottom={.2f,.19f,.17f}; }
    if(a.outfit==OutfitGroup::Medical) { top={.78f,.91f,.88f}; bottom={.28f,.55f,.53f}; }
    if(a.outfit==OutfitGroup::Security) { top={.29f,.33f,.36f}; bottom={.19f,.22f,.25f}; }
    const Color skin=a.robot?Color{.53f,.65f,.69f}:Color{.5f+(a.palette%4)*.08f,.34f+(a.palette%4)*.07f,.25f+(a.palette%4)*.06f};
    const Color hair=colors[(a.palette/25)%5];
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D); glDisable(GL_CULL_FACE); glDepthFunc(GL_LEQUAL);
    Lower(a.lower,bottom,step);
    Rect(-.35f,.65f-step,.13f,.48f,top); Rect(.22f,.65f+step,.13f,.48f,top);
    Upper(a.upper,top,back);
    Rect(-.18f,1.18f,.36f,.32f,skin);
    Hair(a.hair,hair,back);
    if(!back) {
        Rect(-.12f,1.32f,.065f,.045f,Dark); Rect(.055f,1.32f,.065f,.045f,Dark);
        Rect(-.04f,1.23f,.08f,.025f,Dark);
        if(a.robot) Rect(-.15f,1.31f,.3f,.055f,{.1f,.9f,1});
    }
    if(a.hat>=0) Hat(a.hat,top,back);
    glPopAttrib();
}
}
