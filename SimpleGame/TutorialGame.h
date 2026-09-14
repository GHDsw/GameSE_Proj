#pragma once
#include <string>
#include <vector>
#include "MapSystem.h"
class Renderer;
namespace Tutorial {
struct Color { float r,g,b; };
static const Color Cyan={.08f,.9f,1}, Pink={1,.12f,.48f}, Gold={1,.63f,.19f}, Wall={.13f,.18f,.24f};
struct Box { float x,y,z,w,h,d; Color c; bool solid,glow; };
enum class Stage { Home,Fixer,Module,Return,Done };
enum class Dialog { None,Terminal,Intro,Offer,Mechanic,Confirm,Thanks,Angry,Reminder,Payment,Result,Pause,WorldSite,CityService };
enum class Method { None,Paid,Forced };
enum class Target { None,Portal,Terminal,Fixer,Mechanic,WorldSite,CityService };
extern std::vector<Box> scene;
extern bool keys[256];
extern int width,height,lastTime,credits,reputation,relation;
extern float px,pz,cx,cz,elapsed,clockTime,facing,walk;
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
