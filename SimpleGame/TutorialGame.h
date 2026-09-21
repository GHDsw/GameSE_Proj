#pragma once
#include <string>
#include <vector>
#include "MapSystem.h"
#include "SceneGraph.h"
class Renderer;
namespace Tutorial {
static const Color Cyan={.08f,.9f,1}, Pink={1,.12f,.48f}, Gold={1,.63f,.19f}, Wall={.13f,.18f,.24f};
enum class Stage { Home,Fixer,Module,Return,Done };
enum class Dialog { None,Terminal,Intro,Offer,Mechanic,Confirm,Thanks,Angry,Reminder,Payment,Result,Pause,WorldSite,CityService };
enum class Method { None,Paid,Forced };
enum class Target { None,Portal,Terminal,Fixer,Mechanic,WorldSite,CityService };
extern bool keys[256];
extern int width,height,lastTime,credits,reputation,relation;
inline float& PlayerX() { return PlayerActor().local.x; }
inline float& PlayerZ() { return PlayerActor().local.z; }
inline float& PlayerFacing() { return PlayerActor().local.yaw; }
extern float cx,cz,elapsed,clockTime,walk;
extern bool doorOpen,hasModule,rewarded,moved;
extern Stage stage;
extern Dialog dialog;
extern Method method;
extern Renderer* renderer;
float Min(float a,float b);
float Max(float a,float b);
float Clamp(float v,float a,float b);
float Dist(float x,float z,float a,float b);
Target Nearby();
bool Visible(float x,float z);
void BuildLevel();
void Reset();
void KeyDown(unsigned char,int,int);
void KeyUp(unsigned char,int,int);
void Entry(int);
void Update(int);
void Render();
void Reshape(int,int);
}
