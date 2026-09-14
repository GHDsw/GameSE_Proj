#include "stdafx.h"
#include <windows.h>
#include "Renderer.h"
#include "TutorialGame.h"
#include "ProceduralWorld.h"
#include "CityGenerator.h"
#include "Dependencies/freeglut.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cwchar>

namespace Tutorial {
void Cube(float x,float y,float z,float w,float h,float d,Color c,bool glow=false) {
    if(glow) glDisable(GL_LIGHTING);
    glColor3f(c.r,c.g,c.b); glPushMatrix(); glTranslatef(x,y,z); glScalef(w,h,d); glutSolidCube(1); glPopMatrix();
    if(glow) glEnable(GL_LIGHTING);
}
void Ring(float x,float z,Color c,float radius) {
    glDisable(GL_LIGHTING); glColor3f(c.r,c.g,c.b); glLineWidth(2); glBegin(GL_LINE_LOOP);
    for(int i=0;i<48;++i) { float a=i*6.2831853f/48; glVertex3f(x+std::cos(a)*radius,.045f,z+std::sin(a)*radius); }
    glEnd(); glLineWidth(1); glEnable(GL_LIGHTING);
}
// Roles differ in silhouette, accessories and material, not only their tint.
void Person(float x,float z,Color c,bool player,bool mechanic=false) {
    glDisable(GL_LIGHTING); glColor3f(.025f,.03f,.05f);
    glBegin(GL_TRIANGLE_FAN); glVertex3f(x,.025f,z);
    for(int i=0;i<=24;++i) { float a=i*6.2831853f/24; glVertex3f(x+.43f*std::cos(a),.025f,z+.3f*std::sin(a)); }
    glEnd(); glEnable(GL_LIGHTING);
    glPushMatrix(); glTranslatef(x,0,z); if(player) glRotatef(facing,0,1,0);
    float step=player && dialog==Dialog::None && (keys['w']||keys['a']||keys['s']||keys['d'])?std::sin(walk)*.12f:0;
    Cube(-.14f,.24f,step,.2f,.46f,.22f,{.09f,.12f,.16f});
    Cube(.14f,.24f,-step,.2f,.46f,.22f,{.09f,.12f,.16f});
    Cube(-.14f,.08f,.07f+step,.23f,.16f,.35f,{.04f,.06f,.09f});
    Cube(.14f,.08f,.07f-step,.23f,.16f,.35f,{.04f,.06f,.09f});
    Cube(0,.82f,0,mechanic?.62f:.5f,.65f,.34f,c);
    Cube(0,1.3f,0,.32f,.34f,.3f,{.58f,.42f,.32f});
    Cube(-.34f,.77f,0,.15f,.52f,.19f,{.27f,.33f,.38f});
    Cube(.34f,.77f,0,.15f,.52f,.19f,c);
    if(player) {
        Cube(0,1.02f,.19f,.44f,.22f,.07f,{.12f,.19f,.25f}); // chest armour
        Cube(-.16f,1.05f,.235f,.05f,.16f,.02f,Cyan,true);
        Cube(0,.84f,-.25f,.35f,.44f,.2f,{.1f,.13f,.18f}); // backpack
        Cube(0,1.44f,-.02f,.35f,.12f,.33f,{.05f,.08f,.13f});
        Cube(0,1.32f,.16f,.33f,.075f,.025f,Cyan,true);
        Cube(.34f,.84f,.13f,.17f,.17f,.09f,{.65f,.7f,.74f}); // mechanical forearm
    } else if(mechanic) {
        Cube(0,.68f,.2f,.5f,.65f,.07f,{.24f,.15f,.085f}); // work apron
        Cube(0,1.48f,0,.4f,.14f,.38f,Gold); // cap
        Cube(-.1f,1.34f,.17f,.13f,.1f,.04f,Cyan,true);
        Cube(.1f,1.34f,.17f,.13f,.1f,.04f,Cyan,true); // goggles
        Cube(.33f,.55f,.18f,.08f,.34f,.07f,{.65f,.69f,.72f}); // tool
        for(int i=0;i<3;++i) Cube(-.17f+i*.17f,.62f,.26f,.055f,.2f,.045f,Gold);
    } else {
        Cube(0,.45f,0,.63f,.55f,.4f,{.23f,.06f,.15f}); // long coat
        Cube(0,1.5f,0,.62f,.07f,.5f,{.1f,.04f,.1f}); // broad hat
        Cube(0,1.6f,0,.34f,.17f,.3f,{.15f,.06f,.14f});
        Cube(.12f,.95f,.19f,.07f,.07f,.025f,Gold,true); // lapel pin
        Cube(.4f,.65f,.24f,.27f,.35f,.05f,Cyan,true); // data pad
        Cube(0,1.32f,.17f,.32f,.065f,.025f,{.04f,.035f,.06f});
    }
    glPopMatrix();
}
void Label(float x,float y,float z,const wchar_t* s,Color c) {
    if(renderer) renderer->DrawWorldText(x,y,z,s,c.r,c.g,c.b);
}
bool Sheltered(float x,float z) {
    (void)x; (void)z;
    return !GetMapInfo(currentMap).rain;
}
unsigned Hash(int x,int z) {
    unsigned h=static_cast<unsigned>(x)*374761393u+static_cast<unsigned>(z)*668265263u;
    h=(h^(h>>13))*1274126177u; return h^(h>>16);
}
void Rain() {
    const auto& map=GetMapInfo(currentMap);
    if(!map.rain) return;
    // Fixed world cells, not a narrow hard-coded rectangle or correlated modulo coordinates.
    // Conservative ground-plane coverage includes rain at height and wide-window edges.
    float reach=map.cameraSpan*(1+float(width)/height)+12;
    // Clamp to the authored environment, including its background buildings.
    // This also bounds the work for unusually wide or nearly minimized windows.
    int x0=int(Max(map.minX-8,std::floor(cx-reach))),x1=int(Min(map.maxX+8,std::ceil(cx+reach)));
    int z0=int(Max(map.minZ-12,std::floor(cz-reach))),z1=int(Min(map.maxZ+8,std::ceil(cz+reach)));
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT);
    glDisable(GL_LIGHTING); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBegin(GL_LINES);
    for(int ix=x0;ix<=x1;++ix) for(int iz=z0;iz<=z1;++iz) {
        unsigned seed=Hash(ix,iz);
        for(int drop=0;drop<2;++drop) {
            float x=ix+((seed>>(drop*7))&255)/255.f;
            float z=iz+((seed>>(drop*5+8))&255)/255.f;
            if(Sheltered(x,z)) continue;
            float phase=std::fmod(clockTime*(5.5f+(seed%9)*.13f)+(seed%997)*.017f+drop*3.f,9.f);
            float y=9-phase;
            glColor4f(.48f,.7f,.86f,.38f);
            glVertex3f(x,y,z); glVertex3f(x+.08f,y+.32f,z+.03f);
        }
    }
    glEnd();
    // Sparse expanding splash rings on exposed street pavement.
    for(int ix=int(Max(map.minX,std::floor(cx-20)));ix<Min(map.maxX,cx+20);++ix)
    for(int iz=int(Max(map.minZ,std::floor(cz-20)));iz<Min(map.maxZ,cz+20);++iz) {
        unsigned seed=Hash(ix,iz); if(seed%3 || Sheltered(ix+.5f,iz+.5f)) continue;
        float phase=std::fmod(clockTime*1.6f+(seed%97)*.17f,1.f);
        glColor4f(.23f,.52f,.65f,(1-phase)*.3f);
        glBegin(GL_LINE_LOOP);
        for(int j=0;j<12;++j) { float a=j*6.2831853f/12; glVertex3f(ix+.5f+std::cos(a)*phase*.2f,.032f,iz+.5f+std::sin(a)*phase*.2f); }
        glEnd();
    }
    glPopAttrib();
}
void World() {
    glEnable(GL_DEPTH_TEST); glEnable(GL_LIGHTING); glEnable(GL_LIGHT0); glEnable(GL_LIGHT1);
    glEnable(GL_COLOR_MATERIAL); glColorMaterial(GL_FRONT_AND_BACK,GL_AMBIENT_AND_DIFFUSE); glEnable(GL_NORMALIZE);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    double aspect=double(width)/height, span=GetMapInfo(currentMap).cameraSpan;
    glOrtho(-span*aspect,span*aspect,-span,span,-70,100);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glRotatef(38,1,0,0); glRotatef(-45,0,1,0); glTranslatef(-cx,-.6f,-cz);
    GLfloat ambient[]={.24f,.28f,.4f,1}, key[]={.5f,.68f,.85f,1}, pos[]={-5,10,4,0};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT,ambient); glLightfv(GL_LIGHT0,GL_DIFFUSE,key); glLightfv(GL_LIGHT0,GL_POSITION,pos);
    GLfloat neon[]={.9f,.04f,.3f,1}, neonPos[]={0,3,0,1};
    glLightfv(GL_LIGHT1,GL_DIFFUSE,neon); glLightfv(GL_LIGHT1,GL_POSITION,neonPos); glLightf(GL_LIGHT1,GL_QUADRATIC_ATTENUATION,.08f);
    float drawReach=float(span)*(1+float(aspect))+12;
    for(const auto& b:scene) {
        if(currentMap==MapId::World && (std::fabs(b.x-cx)>drawReach+b.w || std::fabs(b.z-cz)>drawReach+b.d)) continue;
        Cube(b.x,b.y,b.z,b.w,b.h,b.d,b.c,b.glow);
    }
    if(currentMap==MapId::City) {
        for(const auto& citizen:CityPopulation()) {
            glPushMatrix(); glTranslatef(citizen.x,0,citizen.z); glRotatef(citizen.facing,0,1,0);
            const bool robot=citizen.role==CitizenRole::Robot;
            const bool soldier=citizen.role==CitizenRole::Soldier;
            Color coat=robot?Color{.55f,.62f,.67f}:soldier?Color{.23f,.25f,.27f}:Color{.32f,.45f,.52f};
            Cube(0,.85f,0,soldier?.65f:.5f,.65f,.35f,coat);
            Cube(0,1.35f,0,.32f,.34f,.32f,robot?coat:Color{.62f,.45f,.34f});
            for(int side=-1;side<=1;side+=2) {
                Cube(side*.14f,.25f,0,.2f,.5f,.22f,coat);
                Cube(side*.36f,.85f,0,.15f,.5f,.2f,coat);
            }
            if(robot) {
                Cube(0,1.35f,.18f,.26f,.08f,.05f,Cyan,true);
                Cube(0,1.64f,0,.06f,.25f,.06f,coat);
            } else if(soldier) {
                Cube(0,1.53f,0,.42f,.17f,.4f,coat);
                Cube(.35f,.75f,.2f,.12f,.65f,.15f,{.07f,.08f,.09f});
            }
            glPopMatrix();
        }
    }
    if(currentMap==MapId::Interior) {
        const auto* building=InteriorBuilding();
        if(building && building->use!=BuildingUse::Apartment)
            Person(0,0,building->use==BuildingUse::Workshop?Gold:Cyan,false,building->use==BuildingUse::Workshop);
        if(building && building->use==BuildingUse::Workshop && method==Method::None && IsContractCity())
            Cube(0,1.18f,-2.5f,.6f,.3f,.4f,Cyan,true);
    }
    Person(px,pz,{.1f,.48f,.55f},true); Ring(px,pz,Cyan,.44f);
    for(const auto& portal:portals) {
        Ring(portal.x,portal.z,Cyan,.5f);
        Label(portal.x,1.9f,portal.z,portal.label.c_str(),Cyan);
    }
    float gx=0,gz=0;
    if(QuestMarker(gx,gz)) {
        Ring(gx,gz,Gold,.7f+std::sin(clockTime*3)*.08f);
        float dist=Dist(px,pz,gx,gz);
        for(float t=1;t<Min(dist,5);t+=.7f) Cube(px+(gx-px)*t/dist,.04f,pz+(gz-pz)*t/dist,.075f,.025f,.075f,Gold,true);
    }
    if(currentMap==MapId::Interior) Label(0,2.8f,-5.8f,CityInteriorName().c_str(),Cyan);
    if(currentMap==MapId::City) Label(0,3,0,Profile(CurrentCity().site.corporation).name,Gold);
    if(currentMap==MapId::World) {
        for(const auto& site:ActiveWorldSites()) {
            if(Dist(px,pz,site.x,site.z)>45) continue;
            if(site.kind==WorldSiteKind::City) {
                const auto& profile=Profile(site.corporation);
                Label(site.x,4,site.z-10,profile.name,{profile.r,profile.g,profile.b});
                Ring(site.x,site.z-10,Cyan,.65f);
            } else {
                Label(site.x,2.5f,site.z,L"무법자 야영지",Pink);
                Ring(site.x,site.z-4,Pink,.6f);
            }
        }
    }
    Rain();
}

void Rect(float x,float y,float w,float h,Color c,float alpha=1) {
    glColor4f(c.r,c.g,c.b,alpha); glBegin(GL_QUADS);
    glVertex2f(x,y); glVertex2f(x+w,y); glVertex2f(x+w,y+h); glVertex2f(x,y+h); glEnd();
}
void Text(float x,float y,const std::wstring& text,Color c=Cyan) {
    if(renderer) renderer->DrawText(x,y,text,c.r,c.g,c.b);
}
std::wstring Objective() {
    switch(stage) {
    case Stage::Home: return L"집을 나가 픽서를 만나세요";
    case Stage::Fixer: return L"의뢰소에 들어가 픽서와 대화하세요";
    case Stage::Module: return L"수리공에게서 회수 모듈을 확보하세요";
    case Stage::Return: return L"픽서에게 돌아가 모듈을 전달하세요";
    default: return L"의뢰 완료";
    }
}
void HUD() {
    glDisable(GL_DEPTH_TEST); glDisable(GL_LIGHTING);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    float scale=Min(width/1280.f,height/800.f);
    int vw=int(1280*scale),vh=int(800*scale);
    glViewport((width-vw)/2,(height-vh)/2,vw,vh);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0,1280,800,0,-1,1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    Rect(24,22,870,110,{.015f,.025f,.055f},.94f); Rect(24,22,4,110,Pink);
    Text(44,49,MapPath(),Pink);
    Text(44,82,Objective(),{.91f,.94f,1});
    Text(44,114,L"WASD 이동   E 상호작용   1/2/3 선택   Esc 메뉴   P 후처리",{.5f,.62f,.7f});
    Rect(980,22,276,82,{.015f,.025f,.055f},.94f);
    Text(1000,50,L"소지금  "+std::to_wstring(credits),Gold);
    int seconds=int(elapsed); wchar_t time[80];
    swprintf_s(time,80,L"시간 %02d:%02d / 명성 %d",seconds/60,seconds%60,reputation);
    Text(1000,83,time,{.65f,.75f,.8f});
    if(currentMap==MapId::World) {
        Rect(24,140,1000,42,{.015f,.025f,.055f},.92f);
        Text(44,168,WorldStatus(),Gold);
    }
    if(dialog==Dialog::None) {
        std::wstring hint;
        switch(Nearby()) {
        case Target::WorldSite: hint=L"[E] 도시 입장 / 야영지 정찰"; break;
        case Target::CityService: hint=L"[E] 시설 안내"; break;
        case Target::Portal: {
            int index=NearbyPortal();
            if(index>=0) hint=std::wstring(L"[E] ")+portals[index].label;
            break;
        }
        case Target::Terminal: hint=L"[E] 관리비 독촉 확인"; break;
        case Target::Fixer: hint=L"[E] 픽서와 대화"; break;
        case Target::Mechanic: hint=L"[E] 수리공과 대화"; break;
        default: hint=moved?L"황색 안내를 따라 이동하세요":L"WASD로 출구를 향해 이동하세요"; break;
        }
        Rect(340,715,600,55,{.015f,.025f,.055f},.94f); Text(365,750,hint,Gold);
    } else {
        Rect(100,500,1080,274,{.015f,.025f,.05f},.98f); Rect(100,500,4,274,Pink);
        std::vector<std::wstring> lines;
        switch(dialog) {
        case Dialog::WorldSite: lines=WorldSiteDescription(); break;
        case Dialog::CityService: lines=CityServiceText(); break;
        case Dialog::Terminal: lines={L"주거 관리 단말기",L"관리비가 연체되었습니다. 임플란트 보장 계약은 내일 만료됩니다.",L"아래층 픽서가 일거리를 찾습니다. 오늘 벌면 내일은 살 수 있겠죠.",L"[E] 닫기"}; break;
        case Dialog::Intro: lines={L"픽서",L"이 도시의 임플란트 공방에 회수 모듈이 있어.",L"고객이 돌려받고 싶대. 어디에 쓰였는지는 묻지 말고.",L"[E] 의뢰 내용 확인"}; break;
        case Dialog::Offer: lines={L"의뢰 / 첫 회수",ContractSummary(),L"회수 모듈 전달 / 보상 300크레딧",L"[1] 의뢰 수락   [2] 나중에"}; break;
        case Dialog::Mechanic: lines={L"수리공",L"그 모듈? 내가 고쳤어. 네 고객은 수리비도 안 줬다고.",L"120크레딧은 주고 가져가.",L"[1] 120 지불   [2] 강제 회수   [3] 그만두기"}; break;
        case Dialog::Confirm: lines={L"강제 회수 확인",L"죄 없는 수리공에게 값을 치르지 않고 물품을 빼앗습니다.",L"지금 돈은 들지 않지만 수리공의 신뢰를 잃습니다.",L"[1] 강제 회수 진행   [2] 돌아가기"}; break;
        case Dialog::Thanks: lines={L"수리공",L"적어도 일한 값은 치르는군. 기억해 둘게.",L"모듈을 확보했습니다. 픽서에게 돌아가세요.",L"[E] 닫기"}; break;
        case Dialog::Angry: lines={L"수리공",L"그래, 가져가. 다음에 도움이 필요하면 딴 데 알아봐.",L"모듈을 강제로 확보했습니다. 픽서에게 돌아가세요.",L"[E] 닫기"}; break;
        case Dialog::Reminder: lines={L"아직 준비되지 않았습니다",L"현재 목표를 확인하세요. 픽서는 회수 모듈을 기다립니다.",L"[E] 닫기"}; break;
        case Dialog::Payment: lines={L"픽서 / 보상 지급",L"번호 맞네. 저쪽은 과정 안 물어. 여기 300.",L"일 하나 끝났고, 하루 더 살았네.",L"[E] 결과 확인"}; break;
        case Dialog::Result: lines={L"의뢰 완료 / 첫 회수",
            method==Method::Paid?L"정당한 거래 / 수리공 신뢰 +1":L"강제 회수 / 수리공 신뢰 -1",
            L"최종 소지금: "+std::to_wstring(credits)+L"크레딧 / 명성 +1",
            L"기업은 자산을 되찾았습니다. 당신의 선택은 한 사람에게 남습니다.",
            L"[1] 처음부터   [2] 종료"}; break;
        case Dialog::Pause: lines={L"일시정지",L"[1] 계속하기",L"[2] 처음부터",L"[3] 종료"}; break;
        default: break;
        }
        for(size_t i=0;i<lines.size();++i) Text(128,537+float(i)*43,lines[i],i==0?Pink:Color{.88f,.93f,.96f});
    }
    glDisable(GL_BLEND); glViewport(0,0,width,height);
}
void Render() {
    if(!renderer || width<16 || height<16) return;
    renderer->BeginScene(); World(); renderer->Composite(); HUD(); glutSwapBuffers();
}
void Reshape(int w,int h) {
    width=w>0?w:1; height=h>0?h:1;
    if(renderer) renderer->Resize(width,height);
    glViewport(0,0,width,height);
}

}

// Offscreen scene -> bright extraction -> separable blur -> tone/color/vignette.
// All programs are embedded, so launching the EXE from another directory is safe.
namespace {
const char* FullscreenVS=R"GLSL(#version 120
varying vec2 uv;
void main(){ uv=gl_MultiTexCoord0.xy; gl_Position=gl_Vertex; }
)GLSL";
const char* BloomFS=R"GLSL(#version 120
uniform sampler2D source;
uniform vec2 direction;
uniform int extractOnly;
varying vec2 uv;
void main(){
    vec3 c;
    if(extractOnly==1) {
        c=texture2D(source,uv).rgb;
        float brightness=max(c.r,max(c.g,c.b));
        c*=smoothstep(0.65,1.1,brightness);
    } else {
        c=texture2D(source,uv).rgb*0.227027;
        c+=texture2D(source,uv+direction*1.384615).rgb*0.316216;
        c+=texture2D(source,uv-direction*1.384615).rgb*0.316216;
        c+=texture2D(source,uv+direction*3.230769).rgb*0.070270;
        c+=texture2D(source,uv-direction*3.230769).rgb*0.070270;
    }
    gl_FragColor=vec4(c,1.0);
}
)GLSL";
const char* ComposeFS=R"GLSL(#version 120
uniform sampler2D scene;
uniform sampler2D bloom;
varying vec2 uv;
void main(){
    vec3 c=texture2D(scene,uv).rgb+texture2D(bloom,uv).rgb*0.38;
    c=vec3(1.0)-exp(-c*1.22);
    c=pow(max(c,vec3(0.0)),vec3(0.88));
    c=mix(vec3(dot(c,vec3(0.2126,0.7152,0.0722))),c,1.08);
    float edge=smoothstep(0.23,0.76,length(uv-0.5));
    c*=1.0-edge*0.20;
    gl_FragColor=vec4(c,1.0);
}
)GLSL";
void AllocateTexture(GLuint& texture,int w,int h) {
    glGenTextures(1,&texture); glBindTexture(GL_TEXTURE_2D,texture);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,w,h,0,GL_RGBA,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
}
Renderer::Renderer(int width,int height) {
    fontDC_=CreateCompatibleDC(nullptr);
    initialized_=fontDC_!=nullptr;
    bloomProgram_=CreateProgram(BloomFS);
    composeProgram_=CreateProgram(ComposeFS);
    Resize(width,height);
}
Renderer::~Renderer() {
    ReleaseTargets();
    for(auto& item:textCache_) glDeleteTextures(1,&item.second.texture);
    if(bloomProgram_) glDeleteProgram(bloomProgram_);
    if(composeProgram_) glDeleteProgram(composeProgram_);
    if(fontDC_) DeleteDC(static_cast<HDC>(fontDC_));
}
GLuint Renderer::CreateProgram(const char* fragment) {
    GLuint program=glCreateProgram();
    if(!program) return 0;
    const GLenum stages[2]={GL_VERTEX_SHADER,GL_FRAGMENT_SHADER};
    const char* sources[2]={FullscreenVS,fragment};
    for(int i=0;i<2;++i) {
        GLuint shader=glCreateShader(stages[i]);
        if(!shader) { glDeleteProgram(program); return 0; }
        glShaderSource(shader,1,&sources[i],nullptr); glCompileShader(shader);
        GLint ok=0; glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
        if(!ok) {
            char log[2048]={}; glGetShaderInfoLog(shader,sizeof(log),nullptr,log);
            std::fprintf(stderr,"Postprocess shader failed: %s\n",log);
            glDeleteShader(shader); glDeleteProgram(program); return 0;
        }
        glAttachShader(program,shader); glDeleteShader(shader);
    }
    glLinkProgram(program); GLint ok=0; glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok) {
        char log[2048]={}; glGetProgramInfoLog(program,sizeof(log),nullptr,log);
        std::fprintf(stderr,"Postprocess link failed: %s\n",log);
        glDeleteProgram(program); return 0;
    }
    return program;
}
void Renderer::ReleaseTargets() {
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glDeleteFramebuffers(1,&sceneFbo_); glDeleteTextures(1,&sceneColor_); glDeleteRenderbuffers(1,&depth_);
    glDeleteFramebuffers(2,bloomFbo_); glDeleteTextures(2,bloomColor_);
    sceneFbo_=sceneColor_=depth_=0;
    bloomFbo_[0]=bloomFbo_[1]=bloomColor_[0]=bloomColor_[1]=0;
    postReady_=false;
}
void Renderer::Resize(int width,int height) {
    width_=width>0?width:1; height_=height>0?height:1;
    ReleaseTargets();
    if(!bloomProgram_ || !composeProgram_) return;
    bloomW_=width_/2>0?width_/2:1; bloomH_=height_/2>0?height_/2:1;
    AllocateTexture(sceneColor_,width_,height_);
    glGenFramebuffers(1,&sceneFbo_); glBindFramebuffer(GL_FRAMEBUFFER,sceneFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,sceneColor_,0);
    glGenRenderbuffers(1,&depth_); glBindRenderbuffer(GL_RENDERBUFFER,depth_);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,width_,height_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth_);
    bool ok=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    glGenFramebuffers(2,bloomFbo_);
    for(int i=0;i<2;++i) {
        AllocateTexture(bloomColor_[i],bloomW_,bloomH_);
        glBindFramebuffer(GL_FRAMEBUFFER,bloomFbo_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,bloomColor_[i],0);
        ok=ok && glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0); glBindTexture(GL_TEXTURE_2D,0); glBindRenderbuffer(GL_RENDERBUFFER,0);
    if(!ok) { std::fprintf(stderr,"Postprocess framebuffer unavailable: using direct rendering.\n"); ReleaseTargets(); }
    else postReady_=true;
}
void Renderer::BeginScene() {
    glUseProgram(0); glActiveTexture(GL_TEXTURE0); glDisable(GL_TEXTURE_2D);
    glBindFramebuffer(GL_FRAMEBUFFER,postReady_ && postEnabled_?sceneFbo_:0);
    glViewport(0,0,width_,height_);
    glDepthMask(GL_TRUE); glClearColor(.025f,.035f,.07f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
}
void Renderer::Quad() {
    glBegin(GL_QUADS);
    glTexCoord2f(0,0); glVertex2f(-1,-1);
    glTexCoord2f(1,0); glVertex2f(1,-1);
    glTexCoord2f(1,1); glVertex2f(1,1);
    glTexCoord2f(0,1); glVertex2f(-1,1);
    glEnd();
}
void Renderer::Composite() {
    if(!postReady_ || !postEnabled_) return;
    glDisable(GL_DEPTH_TEST); glDisable(GL_LIGHTING); glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0); glEnable(GL_TEXTURE_2D);
    glUseProgram(bloomProgram_); glUniform1i(glGetUniformLocation(bloomProgram_,"source"),0);
    glViewport(0,0,bloomW_,bloomH_);
    glBindFramebuffer(GL_FRAMEBUFFER,bloomFbo_[0]); glBindTexture(GL_TEXTURE_2D,sceneColor_);
    glUniform1i(glGetUniformLocation(bloomProgram_,"extractOnly"),1); Quad();
    glUniform1i(glGetUniformLocation(bloomProgram_,"extractOnly"),0);
    int current=0;
    for(int pass=0;pass<6;++pass) {
        int target=1-current;
        glBindFramebuffer(GL_FRAMEBUFFER,bloomFbo_[target]); glBindTexture(GL_TEXTURE_2D,bloomColor_[current]);
        glUniform2f(glGetUniformLocation(bloomProgram_,"direction"),pass%2?0:1.f/bloomW_,pass%2?1.f/bloomH_:0);
        Quad(); current=target;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0); glViewport(0,0,width_,height_);
    glUseProgram(composeProgram_);
    glUniform1i(glGetUniformLocation(composeProgram_,"scene"),0);
    glUniform1i(glGetUniformLocation(composeProgram_,"bloom"),1);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,sceneColor_);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D,bloomColor_[current]);
    glActiveTexture(GL_TEXTURE0); Quad();
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D,0); glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,0); glDisable(GL_TEXTURE_2D);
}
Renderer::TextImage Renderer::MakeText(const std::wstring& text,int size) {
    TextImage image;
    HDC dc=static_cast<HDC>(fontDC_);
    if(!dc || text.empty()) return image;
    HFONT font=CreateFontW(-size,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,HANGUL_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Malgun Gothic");
    if(!font) return image;
    HGDIOBJ oldFont=SelectObject(dc,font);
    SIZE measured={};
    if(!GetTextExtentPoint32W(dc,text.c_str(),static_cast<int>(text.size()),&measured)) {
        SelectObject(dc,oldFont); DeleteObject(font); return image;
    }
    image.width=measured.cx+4; image.height=measured.cy+4;
    BITMAPINFO info={}; info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=image.width; info.bmiHeader.biHeight=-image.height;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32; info.bmiHeader.biCompression=BI_RGB;
    void* bits=nullptr;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!bitmap || !bits) { SelectObject(dc,oldFont); DeleteObject(font); return {}; }
    HGDIOBJ oldBitmap=SelectObject(dc,bitmap);
    std::memset(bits,0,static_cast<size_t>(image.width)*image.height*4);
    SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(255,255,255));
    TextOutW(dc,2,2,text.c_str(),static_cast<int>(text.size())); GdiFlush();
    auto pixels=static_cast<unsigned char*>(bits);
    // GDI's alpha byte is undefined. Derive coverage from the white grayscale glyph.
    for(int i=0;i<image.width*image.height;++i) {
        unsigned char a=pixels[i*4];
        pixels[i*4]=pixels[i*4+1]=pixels[i*4+2]=255; pixels[i*4+3]=a;
    }
    glGenTextures(1,&image.texture); glBindTexture(GL_TEXTURE_2D,image.texture);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,bits);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    SelectObject(dc,oldBitmap); DeleteObject(bitmap);
    SelectObject(dc,oldFont); DeleteObject(font); return image;
}
void Renderer::DrawText(float x,float baseline,const std::wstring& text,float r,float g,float b,int size) {
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D); glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    std::wstring key=std::to_wstring(size)+L":"+text;
    auto it=textCache_.find(key);
    if(it==textCache_.end()) {
        // Timer text changes each second. Keep the cache bounded during long idle runs.
        if(textCache_.size()>=256) {
            for(auto& item:textCache_) glDeleteTextures(1,&item.second.texture);
            textCache_.clear();
        }
        it=textCache_.emplace(key,MakeText(text,size)).first;
    }
    const auto& image=it->second;
    if(image.texture) {
        float y=baseline-size,w=static_cast<float>(image.width),h=static_cast<float>(image.height);
        glBindTexture(GL_TEXTURE_2D,image.texture); glColor4f(r,g,b,1);
        glBegin(GL_QUADS);
        glTexCoord2f(0,0); glVertex2f(x,y); glTexCoord2f(1,0); glVertex2f(x+w,y);
        glTexCoord2f(1,1); glVertex2f(x+w,y+h); glTexCoord2f(0,1); glVertex2f(x,y+h);
        glEnd();
    }
    glPopAttrib();
}
void Renderer::DrawWorldText(float x,float y,float z,const std::wstring& text,float r,float g,float b) {
    GLdouble model[16],projection[16],eye[4]={},clip[4]={};
    glGetDoublev(GL_MODELVIEW_MATRIX,model); glGetDoublev(GL_PROJECTION_MATRIX,projection);
    double point[4]={x,y,z,1};
    for(int row=0;row<4;++row) for(int col=0;col<4;++col) eye[row]+=model[col*4+row]*point[col];
    for(int row=0;row<4;++row) for(int col=0;col<4;++col) clip[row]+=projection[col*4+row]*eye[col];
    if(clip[3]<=0 || std::fabs(clip[0])>clip[3] || std::fabs(clip[1])>clip[3]) return;
    float sx=static_cast<float>((clip[0]/clip[3]*.5+.5)*width_);
    float sy=static_cast<float>((.5-clip[1]/clip[3]*.5)*height_);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0,width_,height_,0,-1,1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    DrawText(sx,sy,text,r,g,b,18);
    glPopMatrix(); glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW);
}
void Renderer::DrawSolidRect(float x,float y,float z,float size,float r,float g,float b,float a) {
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT); glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D);
    glColor4f(r,g,b,a); glBegin(GL_QUADS);
    glVertex3f(x-size*.5f,y-size*.5f,z); glVertex3f(x+size*.5f,y-size*.5f,z);
    glVertex3f(x+size*.5f,y+size*.5f,z); glVertex3f(x-size*.5f,y+size*.5f,z);
    glEnd(); glPopAttrib();
}
